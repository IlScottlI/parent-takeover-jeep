// Cross-language protocol check (test/test_b1link.py): reads command lines built by the bench
// bridge (tools/bench/b1link.py) on stdin and prints what B1's parser makes of each; then
// prints L and R lines exactly as B1 formats them, for the bridge's parser.
#include <stdio.h>
#include <string.h>

#include "steerloop.h"

using namespace steer;

int main() {
  char line[256];
  while (fgets(line, sizeof line, stdin)) {
    line[strcspn(line, "\r\n")] = 0;
    Command c;
    if (!parseCommand(line, c)) {
      printf("BAD\n");
      continue;
    }
    printf("%c %lx %lu %lu %ld %ld %ld %ld %ld %ld\n", c.kind, (unsigned long)c.boot, (unsigned long)c.id,
           (unsigned long)c.gen, (long)c.upper.left, (long)c.upper.center, (long)c.upper.right, (long)c.lower.left,
           (long)c.lower.center, (long)c.lower.right);
  }
  Loop loop;
  Cal u; u.left = 3904; u.center = 2353; u.right = 27;
  Cal lo; lo.left = 300; lo.center = 2000; lo.right = 3800;
  char out[200];
  loopLine(out, sizeof out, 0x1a2b, 100, loop, 0);  // OFF, no calibration
  printf("%s\n", out);
  loop.loadCal(u, lo, 0x00010002);
  loop.linkSeen(110);
  loop.step(110, 2353, 2000);
  loop.start(120);
  loop.linkSeen(130);
  loop.step(130, 2353 - 0.1f * 2326, 2000);  // upper 10 % right
  loopLine(out, sizeof out, 0x1a2b, 130, loop, 4);
  printf("%s\n", out);
  Result r;
  r.code = Result::Refused;
  r.msg = "center both pots first (within 5 %)";
  answerLine(out, sizeof out, 0x1a2b, 5, r);
  printf("%s\n", out);
  return 0;
}
