#pragma once
#include "afxdialogex.h"
#include "ControllerBase.h"
#include "RemoteOperationDialogThread.h"
#include <list>
#include <string>

// CFileTransDlg 对话框

class CFileTransDialog : public CDialogEx
{
	DECLARE_DYNAMIC(CFileTransDialog)

public:
	CFileTransDialog(CWnd* pParent = nullptr);   // 标准构造函数
	virtual ~CFileTransDialog();

// 对话框数据
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_FILETRANS_DIALOG };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX) override;    // DDX/DDV 支持
	virtual BOOL PreTranslateMessage(MSG* pMsg) override;
	virtual BOOL OnInitDialog() override;

	DECLARE_MESSAGE_MAP()

private:
	CEdit pathCtrl;
	CStatic statusText;
	CListCtrl viewCtrl;
	CButton backCtrl;
	CButton flushCtrl;
	CImageList viewImageList;
	CMenu menu;
public:
	afx_msg LRESULT OnThreadReady(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnMessageRecv(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnFlush(WPARAM wParam, LPARAM lParam);
	afx_msg void OnNMDblclkView(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnBnClickedBack();
	afx_msg void OnNMRClickView(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnDestroy();
	afx_msg void OnFileDelete();
	afx_msg void OnBnClickedFlushBtn();
private:
	class CFileOperationController : public CControllerBase
	{
		CString newPath;
		CString curPath;
		CFileTransDialog& dlg;
		bool updating;
		bool isListDir;
		std::list<std::wstring> fileList;
		enum Operations
		{
			NoOperation = 0,
			Delete = 1,
			Copy = 2,
			Cut = 3,
		} opt;
	public:
		CFileOperationController(CFileTransDialog& _dialog) : dlg(_dialog), updating(false), isListDir(false), 
			opt(Operations::NoOperation) {};
		void BeginUpdateFileList(CString newPath, bool isListDir);
		void EndUpdateFileList(Message* pMsg);
		bool IsUpdating() { return updating; }
		virtual bool InitNetworkThread() override { return CControllerBase::InitNetworkThread(dlg); }

		virtual LRESULT OnThreadReady(WPARAM wParam, LPARAM lParam) override;
		virtual LRESULT OnMessageRecv(WPARAM wParam, LPARAM lParam) override;

		LPCTSTR GetCurrentPath() { return curPath; }
		Operations GetOperation() { return opt; }
		CFileOperationController SetOperation(Operations opt) { this->opt = opt; }
		std::list<std::wstring>& GetFileList() { return this->fileList; }
		bool CanSetOperation() { return dlg.viewCtrl.GetFirstSelectedItemPosition() != NULL; }
		bool CanDoOperation() { return opt != Operations::NoOperation; }
		bool DoOperation();
	} fileOperationController;
public:
	
};
