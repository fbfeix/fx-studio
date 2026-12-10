#pragma once

class OBSBasic;

/* Asks before it downloads. The install then goes through pkexec, because
 * this fork has no signed apt repository.
 */
void RunLinuxUpdateCheck(OBSBasic *main, bool manual);
