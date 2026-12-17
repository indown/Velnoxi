/*
 *  Copyright (C) 2026 Velnoxi contributors
 *  This file is part of Velnoxi, a fork of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "PhoneInput.h"
#include "network/httprequesthandler/IHTTPRequestHandler.h"

#include <memory>
#include <string>
#include <vector>

namespace KODI::TEXTINPUT
{

//! \brief Serves the page with the form to fill in on a phone, and takes the form in.
class CPhoneInputPage : public IHTTPRequestHandler
{
public:
  CPhoneInputPage(const std::string& path,
                  const std::string& heading,
                  std::vector<PhoneField> fields,
                  CPhoneInput::Receiver receiver);
  ~CPhoneInputPage() override;

  //! \brief Take nothing in any more, and tell that to who asks for the page.
  void Close();

  IHTTPRequestHandler* Create(const HTTPRequest& request) const override;
  bool CanHandleRequest(const HTTPRequest& request) const override;
  MHD_RESULT HandleRequest() override;
  HttpResponseRanges GetResponseData() const override;

protected:
  bool appendPostData(const char* data, size_t size) override;

private:
  struct Form;

  CPhoneInputPage(const HTTPRequest& request, std::shared_ptr<Form> form);

  std::shared_ptr<Form> m_form; //!< the same for every request
  std::string m_received;
  std::string m_page;
  CHttpResponseRange m_range;
};

} // namespace KODI::TEXTINPUT
