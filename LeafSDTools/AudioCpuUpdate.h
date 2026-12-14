#ifndef AUDIO_SUBCPU_UPDATE_H
#define AUDIO_SUBCPU_UPDATE_H

#define AUDUPD_FAILED              0   // error
#define AUDUPD_OK                  1   // firmware written
#define AUDUPD_BOOTLOADER_UPDATED  2   // sub-CPU bootloader was rewritten
#define AUDUPD_BL_VER_OK           3   // Query BL Version ok
#define AUDUPD_BL_VER_ERR_SERIAL   4
#define AUDUPD_BL_VER_ERR_QUERY    5

void RunAudioCpuMenu();

#endif // AUDIO_SUBCPU_UPDATE_H