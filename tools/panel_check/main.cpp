// Reads panel states (one per line, 17 numbers) and prints, per state,
// the ring as "a b pattern" and the 1024-byte screen as hex.
#include "../../firmware/papr_fw/panel.h"
int main() {
  int v[17];
  while (scanf("%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6],
               &v[7], &v[8], &v[9], &v[10], &v[11], &v[12], &v[13], &v[14], &v[15], &v[16]) == 17) {
    PanelState s;
    s.level = v[0]; s.booting = v[1]; s.duty = v[2]; s.rpm = v[3]; s.vbatMv = v[4]; s.battCritMv = v[5];
    s.alarms = v[6]; s.mode = v[7]; s.bench = v[8]; s.hasDp = v[9]; s.dpPa10 = v[10]; s.tempC = v[11];
    s.muteS = v[12]; s.msg = v[13]; s.flowL = v[14]; s.calK = v[15]; s.runtimeMin = v[16];
    PanelRing r = panelRing(s);
    printf("%d,%d,%d %d,%d,%d %d ", r.a[0], r.a[1], r.a[2], r.b[0], r.b[1], r.b[2], r.pattern);
    uint8_t fb[PANEL_FB];
    panelDraw(s, fb);
    for (int i = 0; i < PANEL_FB; i++) printf("%02x", fb[i]);
    printf("\n");
  }
}
