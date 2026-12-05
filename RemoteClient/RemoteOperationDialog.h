#pragma once
#include "afxdialogex.h"
#include "FileTransDialog.h"
#include <list>
#include <string>

// CRemoteOperationDialog 对话框

class CRemoteOperationDialog : public CDialogEx
{
	DECLARE_DYNAMIC(CRemoteOperationDialog)

public:
	CRemoteOperationDialog(CWnd* pParent = nullptr);   // 标准构造函数
	virtual ~CRemoteOperationDialog();

// 对话框数据
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_PROGRESS_DIALOG };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX) override;    // DDX/DDV 支持
	virtual BOOL OnInitDialog() override;
	

	DECLARE_MESSAGE_MAP()

private:
	CStatic status;
	CButton cancel;
	CFont font;
	HANDLE hNetworkThread;
	bool finished;
	bool canceled;
	std::list<std::wstring>::iterator itor;

	LPCTSTR GetOperationString();
	FileOperationRequest::FileOperations GetOperationCode();
	void OnSysCommand(UINT nID, LPARAM lParam);

public:
	afx_msg void OnDestroy();	
	afx_msg LRESULT OnThreadReady(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnMessageRecv(WPARAM wParam, LPARAM lParam);
	afx_msg void OnBnClickedCancelprogeess();
	std::list<std::wstring>* pFileList;
	std::wstring destPath;
	HWND noticeWnd;
	CFileTransDialog::CFileOperationController::Operations operation;
	
	afx_msg void OnGetMinMaxInfo(MINMAXINFO* lpMMI);
};

#define WM_FLUSH (WM_USER + 10)
