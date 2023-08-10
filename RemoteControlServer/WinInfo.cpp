#include "WinInfo.h"
#include "Protocols.h"

void GetWinKernelInfo(uint32_t* major, uint32_t* minor, flags_t* arch)
{
#pragma warning(push)
#pragma warning(disable: 4996)
	DWORD kernelVer = GetVersion();
#pragma warning(pop)
	if (major != NULL)
		*major = LOWORD(kernelVer);
	if (minor != NULL)
		*minor = HIWORD(kernelVer);
	if (*arch != NULL)
	{
		SYSTEM_INFO winArchInfo = {};
		GetSystemInfo(&winArchInfo);
		switch (winArchInfo.wProcessorArchitecture)
		{
		case PROCESSOR_ARCHITECTURE_AMD64:
			*arch = WinKernelInfo::WinArch::X64;
			break;
		case PROCESSOR_ARCHITECTURE_ARM:
			*arch = WinKernelInfo::WinArch::ARM32;
			break;
		case PROCESSOR_ARCHITECTURE_ARM64:
			*arch = WinKernelInfo::WinArch::ARM64;
			break;
		case PROCESSOR_ARCHITECTURE_IA64:
			*arch = WinKernelInfo::WinArch::IA64;
			break;
		case PROCESSOR_ARCHITECTURE_INTEL:
			*arch = WinKernelInfo::WinArch::X86;
			break;
		default:
			*arch = WinKernelInfo::WinArch::UNKNOWN;
			break;
		}
	}
}
