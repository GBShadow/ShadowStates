// PspStates Experiment v2 for PSP SLIM by Dark-Alex
// Reversed by plum

// header
#include "pspstates.h"

// info
PSP_MODULE_INFO("pspSleepMode_test", PSP_MODULE_KERNEL | PSP_MODULE_SINGLE_LOAD | PSP_MODULE_SINGLE_START, 1, 1);

// extras.S
extern u32 power_jump_addr;		// 0x0D90
extern u32 ctrl_jump_addr[10];		// 0x0DEC

// global
char umdid[10];				// 0x2F9C
u32 power_addr;				// 0x2F8C
u32 restore_data[2];		// 0x2FB4 - 0x2FB8
SceUID sema_ctrl_id;		// 0x2F98
SceUID second_sema_id;		// 0x2F84
SceUID load_thid;			// 0x2F4C
STMOD_HANDLER previous;		// 0x2F90

// extern
extern int is_running;				// 0x2FA8
extern PspSysEventHandler events;	// 0x2EF0

// sub_0000076C
int OnModuleStart(SceModule *module)
{
	int i, n;
	SceUID fd, memid;
	char *sector_buffer, *filename, *filename_tail;

	if(strcmp(module->modname, "sceKernelLibrary") == 0)
	{
		if(sceKernelBootFrom() == PSP_BOOT_DISC)
		{
			memid = 0;

			if(sceIoDevctl("umd0:", 0x01E28035, NULL, 0, &sector_buffer, 4) < 0)
			{
				memid = sceKernelAllocPartitionMemory(8, "PVD", 0x800, PSP_SMEM_High, NULL);

				if(memid > 0)
				{
					sector_buffer = sceKernelGetBlockHeadAddr(memid);

					fd = sceIoOpen("umd0:", PSP_O_RDONLY, 0);

					if(fd > 0)
					{
						sceIoLseek(fd, 0x10, PSP_SEEK_SET);
						sceIoRead(fd, sector_buffer, 1);
						sceIoClose(fd);
					}
				}
			}

			if(sector_buffer != NULL)
			{
				for(i = 0, n = 0; i < 10; i++)
				{
					if(sector_buffer[0x373 + i] != '-')
						umdid[n++] = sector_buffer[0x373 + i];
				}

				umdid[9] = '\0';
			}

			if(memid > 0)
				sceKernelFreePartitionMemory(memid);
		}
		else if(sceKernelBootFrom() == PSP_BOOT_MS)
		{
			filename = sceKernelInitFileName();

			if(filename != NULL)
			{
				filename_tail = strrchr(filename, '/');
				filename_tail[0] = '\0';

				strncpy(umdid, strrchr(filename, '/') + 1, 9);

				umdid[9] = '\0';
				filename_tail[0] = '/';
			}
		}
	}

	if(sceKernelInitKeyConfig() == PSP_INIT_KEYCONFIG_GAME)
	{
		if(strcmp(module->modname, "sceImpose_Driver") == 0)
		{
			MAKE_STUB(module->text_addr + 0x7E74, sceCtrlPeekBufferPositivePatched);
			ClearCaches();
		}
	}

	return previous ? previous(module) : 0;
}

// module_start
int ss_hw_gate_start(SceSize args, void *argp);
int ss_hw_gate_stop(SceSize args, void *argp);

int module_start(SceSize args, void *argp)
{
	return ss_hw_gate_start(args, argp);
}

// module_stop
int module_stop(SceSize args, void *argp)
{
	return ss_hw_gate_stop(args, argp);
}

