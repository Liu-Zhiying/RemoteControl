#include "WinInfo.h"
#include "Protocols.h"

void GetWinKernelInfo(uint32_t* major, uint32_t* minor, flags_t* arch)
{
#pragma warning(push)
#pragma warning(disable: 4996)
	DWORD kernelVer = GetVersion();
#pragma warning(pop)
	if (major != NULL)
		*major = LOBYTE(LOWORD(kernelVer));
	if (minor != NULL)
		*minor = HIBYTE(LOWORD(kernelVer));
	if (*arch != NULL)
	{
		SYSTEM_INFO winArchInfo = {};
		GetSystemInfo(&winArchInfo);
		switch (winArchInfo.wProcessorArchitecture)
		{
		case PROCESSOR_ARCHITECTURE_AMD64:
			*arch = WinKernelInfo::WinArch::WA_X64;
			break;
		case PROCESSOR_ARCHITECTURE_ARM:
			*arch = WinKernelInfo::WinArch::WA_ARM32;
			break;
		case PROCESSOR_ARCHITECTURE_ARM64:
			*arch = WinKernelInfo::WinArch::WA_ARM64;
			break;
		case PROCESSOR_ARCHITECTURE_IA64:
			*arch = WinKernelInfo::WinArch::WA_IA64;
			break;
		case PROCESSOR_ARCHITECTURE_INTEL:
			*arch = WinKernelInfo::WinArch::WA_X86;
			break;
		default:
			*arch = WinKernelInfo::WinArch::WA_UNKNOWN;
			break;
		}
	}
}
