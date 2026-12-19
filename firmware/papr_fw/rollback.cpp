// With a bootloader that has app rollback turned on, Arduino marks a new image
// as good as soon as it starts. Returning true here leaves that to the sketch,
// which does it after 20 s of running (otaTrial in papr_fw.ino). Bootloaders
// without rollback never ask, and the sketch's own boot counter covers them.
// (In a .cpp so the .ino prototype generator doesn't see the extern "C".)
extern "C" bool verifyRollbackLater() { return true; }
