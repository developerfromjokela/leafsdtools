#ifndef WRITENAND_H
#define WRITENAND_H

void RunWriteNAND(bool unattend);

static const char* const kInstructionText = "[ALL + EEPROM] Writes flash from start to end.\n[ALL OS] keeps original EEPROM(PROD) and parts of bootloader.\n\n";

#endif