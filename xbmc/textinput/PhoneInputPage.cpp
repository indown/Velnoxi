/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "PhoneInputPage.h"

#include "ServiceBroker.h"
#include "resources/LocalizeStrings.h"
#include "resources/ResourcesComponent.h"
#include "threads/CriticalSection.h"
#include "utils/StringUtils.h"
#include "utils/SystemInfo.h"

#include <algorithm>
#include <charconv>
#include <mutex>
#include <utility>

using namespace KODI::TEXTINPUT;

namespace
{
constexpr int LABEL_SEND{38903};
constexpr int LABEL_SENT{38904};
constexpr int LABEL_CHANGE{38905};
constexpr int LABEL_CLOSED{38906};

constexpr size_t MAX_SIZE{8192};

constexpr auto HEAD{R"(<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
:root { color-scheme: dark }
* { box-sizing: border-box }
body { margin: 0; background: #070a12; color: #fff; font: 17px/1.5 system-ui, sans-serif }
main { max-width: 27rem; margin: 0 auto; padding: 2.5rem 1.25rem }
p { margin: 0 0 .25rem; color: #ffffff7a; font-weight: 600 }
h1 { margin: 0 0 1.5rem; font-size: 1.5rem; font-weight: 600 }
label { display: block; margin-bottom: 1.1rem; color: #ffffffb3; font-size: .95rem }
input { display: block; width: 100%; margin-top: .4rem; padding: .85rem 1.2rem; border: 1px solid #ffffff3d;
  border-radius: 1.75rem; outline: 0; background: #ffffff1f; color: #fff; font: inherit; font-size: 1.1rem }
input:focus { border-color: #fff }
button, a { display: block; width: 100%; margin-top: 1.75rem; padding: .85rem; border: 0; border-radius: 1.75rem;
  background: #fff; color: #0a0d16; font: inherit; font-size: 1.1rem; font-weight: 600; text-align: center;
  text-decoration: none }
</style>
)"};
constexpr auto TAIL{"</main>\n</body>\n</html>\n"};

std::string Escape(std::string text)
{
  StringUtils::Replace(text, "&", "&amp;");
  StringUtils::Replace(text, "<", "&lt;");
  StringUtils::Replace(text, ">", "&gt;");
  StringUtils::Replace(text, "\"", "&quot;");
  return text;
}

std::string GetAttributes(TextKind kind)
{
  switch (kind)
  {
    case TextKind::SEARCH:
      return R"(type="search" enterkeyhint="send" required)";
    case TextKind::ADDRESS:
      return R"(type="text" inputmode="url" autocapitalize="none" autocorrect="off" spellcheck="false" required)";
    case TextKind::USERNAME:
      return R"(type="text" autocomplete="username" autocapitalize="none" autocorrect="off" spellcheck="false" required)";
    case TextKind::PASSWORD:
      return R"(type="password" autocomplete="current-password")";
    default:
      return R"(type="text" required)";
  }
}

std::string MakePage(const std::string& heading, const std::string& content)
{
  const std::string name{Escape(CSysInfo::GetAppName())};
  return HEAD + ("<title>" + name + "</title>\n</head>\n<body>\n<main>\n<p>" + name + "</p>\n") +
         "<h1>" + Escape(heading) + "</h1>\n" + content + TAIL;
}
} // namespace

struct CPhoneInputPage::Form
{
  // Sent as plain text, one line for each field, because the web server takes a field left empty
  // in the usual encoding for an error
  std::string ToHTML() const
  {
    std::string html{"<form method=\"post\" enctype=\"text/plain\">\n"};
    for (size_t i = 0; i < fields.size(); ++i)
    {
      html += StringUtils::Format("<label>{}<input name=\"{}\" value=\"{}\" {}></label>\n",
                                  Escape(fields[i].label), i, Escape(fields[i].value),
                                  GetAttributes(fields[i].kind));
    }
    return html + "<button>" + Escape(send) + "</button>\n</form>\n";
  }

  std::vector<std::string> Parse(const std::string& received) const
  {
    std::vector<std::string> values(fields.size());
    for (const std::string& line : StringUtils::Split(received, "\r\n"))
    {
      size_t field{0};
      const char* const end{line.data() + line.size()};
      const auto [sign, error]{std::from_chars(line.data(), end, field)};
      if (error != std::errc{} || sign == end || *sign != '=' || field >= values.size())
        continue;
      values[field].assign(sign + 1, end);
      if (fields[field].kind != TextKind::PASSWORD)
        StringUtils::Trim(values[field]);
    }
    return values;
  }

  std::string path;
  std::string heading;
  std::string send;
  std::string sent;
  std::string change;
  std::string closed;

  CCriticalSection section;
  std::vector<PhoneField> fields;
  CPhoneInput::Receiver receiver; //!< empty once the page is closed
};

CPhoneInputPage::CPhoneInputPage(const std::string& path,
                                 const std::string& heading,
                                 std::vector<PhoneField> fields,
                                 CPhoneInput::Receiver receiver)
  : m_form(std::make_shared<Form>())
{
  const CLocalizeStrings& strings{CServiceBroker::GetResourcesComponent().GetLocalizeStrings()};
  m_form->path = path;
  m_form->heading = heading;
  m_form->send = strings.Get(LABEL_SEND);
  m_form->sent = strings.Get(LABEL_SENT);
  m_form->change = strings.Get(LABEL_CHANGE);
  m_form->closed = strings.Get(LABEL_CLOSED);
  m_form->fields = std::move(fields);
  m_form->receiver = std::move(receiver);
}

CPhoneInputPage::CPhoneInputPage(const HTTPRequest& request, std::shared_ptr<Form> form)
  : IHTTPRequestHandler(request),
    m_form(std::move(form))
{
}

CPhoneInputPage::~CPhoneInputPage() = default;

void CPhoneInputPage::Close()
{
  std::unique_lock lock(m_form->section);
  m_form->receiver = nullptr;
}

IHTTPRequestHandler* CPhoneInputPage::Create(const HTTPRequest& request) const
{
  return new CPhoneInputPage(request, m_form);
}

bool CPhoneInputPage::CanHandleRequest(const HTTPRequest& request) const
{
  return request.pathUrl == m_form->path;
}

MHD_RESULT CPhoneInputPage::HandleRequest()
{
  std::unique_lock lock(m_form->section);

  if (!m_form->receiver)
  {
    m_page = MakePage(m_form->closed, "");
  }
  else if (m_request.method == POST)
  {
    const std::vector<std::string> values{m_form->Parse(m_received)};
    m_form->receiver(values);

    // a form of several fields may have to be corrected, with what was right still in it
    const bool canChange{values.size() > 1};
    for (size_t i = 0; i < values.size(); ++i)
    {
      if (m_form->fields[i].kind != TextKind::PASSWORD)
        m_form->fields[i].value = values[i];
    }
    m_page = MakePage(m_form->sent, canChange ? "<a href=\"" + m_form->path + "\">" +
                                                    Escape(m_form->change) + "</a>\n"
                                              : "");
  }
  else
  {
    m_page = MakePage(m_form->heading, m_form->ToHTML());
  }

  m_range.SetData(m_page.c_str(), m_page.size());
  m_response.type = HTTPMemoryDownloadNoFreeCopy;
  m_response.status = MHD_HTTP_OK;
  m_response.contentType = "text/html";
  m_response.totalLength = m_page.size();
  return MHD_YES;
}

HttpResponseRanges CPhoneInputPage::GetResponseData() const
{
  return {m_range};
}

bool CPhoneInputPage::appendPostData(const char* data, size_t size)
{
  if (m_received.size() + size > MAX_SIZE)
    return false;
  m_received.append(data, size);
  return true;
}
