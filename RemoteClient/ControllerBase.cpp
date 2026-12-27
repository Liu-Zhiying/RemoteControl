#include "ControllerBase.h"
#include "Server Files/Config.h"
#include "PasswordDialog.h"
#include "ClientExt.h"
#include "Server Files/Utils.h"

bool CControllerBase::DecryptoMessage(Message* pMessage)
{
	if (pMessage != NULL)
	{
		if (pMessage->getTypeId() == Message::MessageTypeIds::MT_EncryptoedData)
		{
			EncryptoedData data;
			data.parseFromRawData(pMessage->getContentPtr(), pMessage->getContentByteLen());

			if (globalConfig.encryptoKey.empty())
			{
				CPasswordDialog dialog = {};
				while (true)
				{
					if (dialog.DoModal() != IDOK)
						return false;
#if defined(UNICODE) || defined(_UNICODE)
					std::wstring password = dialog.GetPassword();
#else
					std::wstring password = MultiByteToWide((LPCSTR)dialog.GetPassword());
#endif
					if (!data.decryptoMessage(*pMessage, password))
					{
						continue;
					}
					else
					{
						globalConfig.encryptoKey = password;
						return true;
					}
				}

				return false;
			}
			else
			{
				if (!data.decryptoMessage(*pMessage, globalConfig.encryptoKey))
					return false;
				else
					return true;
			}
		}
	}

	return true;
}

bool CControllerBase::EncryptoMessage(Message* pMessage)
{
	if (globalConfig.encryptoKey.empty())
		return true;

	EncryptoedData data;
	data.encryptoMessage(*pMessage, globalConfig.encryptoKey);
	pMessage->setContentAndTypeId(data);

	return true;
}

void CControllerBase::MessageSend(HANDLE hThread, Message* pMsg)
{
	if (globalConfig.encryptoKey.empty())
	{
		PostThreadMessage(GetThreadId(hThread), WM_SENDMSG, (WPARAM)pMsg, 0);
	}
	else
	{
		EncryptoedData data;
		data.encryptoMessage(*pMsg, globalConfig.encryptoKey);
		pMsg->setContentAndTypeId(data);
		PostThreadMessage(GetThreadId(hThread), WM_SENDMSG, (WPARAM)pMsg, 0);
	}
}

void CControllerBase::MessageSend(Message* pMsg)
{
	if (globalConfig.encryptoKey.empty())
	{ 
		PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)pMsg, 0); 
	}
	else
	{
		EncryptoedData data;
		data.encryptoMessage(*pMsg, globalConfig.encryptoKey);
		pMsg->setContentAndTypeId(data);
		PostThreadMessage(GetThreadId(hNetworkThread), WM_SENDMSG, (WPARAM)pMsg, 0);
	}
}
