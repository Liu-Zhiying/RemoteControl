// SetNameDialog.cpp: 实现文件
//

#include "RemoteClient.h"
#include "afxdialogex.h"
#include "SetNameDialog.h"


// SetNameDialog 对话框

IMPLEMENT_DYNAMIC(CSetNameDialog, CDialogEx)

CSetNameDialog::CSetNameDialog(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_SETNAME, pParent)
	, name(_T(""))
{

}

CSetNameDialog::~CSetNameDialog()
{
}

void CSetNameDialog::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_NAMEEDIT, nameEdit);
	DDX_Text(pDX, IDC_NAMEEDIT, name);
}


BEGIN_MESSAGE_MAP(CSetNameDialog, CDialogEx)
	ON_WM_DESTROY()
	ON_BN_CLICKED(IDOK, &CSetNameDialog::OnBnClickedOk)
END_MESSAGE_MAP()


// SetNameDialog 消息处理程序

void CSetNameDialog::OnDestroy()
{	
	UpdateData(TRUE);

	CDialogEx::OnDestroy();

	// TODO: 在此处添加消息处理程序代码
}

void CSetNameDialog::OnBnClickedOk()
{
	// TODO: 在此添加控件通知处理程序代码
	CDialogEx::OnOK();
}
