#pragma once
#include "afxdialogex.h"


// SetNameDialog 对话框

class CSetNameDialog : public CDialogEx
{
	DECLARE_DYNAMIC(CSetNameDialog)

public:
	CSetNameDialog(CWnd* pParent = nullptr);   // 标准构造函数
	virtual ~CSetNameDialog();

// 对话框数据
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_SETNAME };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV 支持

	CEdit nameEdit;

	DECLARE_MESSAGE_MAP()
public:
	afx_msg void OnDestroy();
	afx_msg void OnBnClickedOk();
	CString name;
};
