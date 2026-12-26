# writes a BlockI drive script that flies the camera along a fixed path and dumps frames (RPG training / tests)
# usage: make_drive.py OUT.txt DUMPDIR PREFIX MODE(0..5) WHAT(final|taau) [N]
import sys, math
out, ddir, pre, mode, what = sys.argv[1:6]; N = int(sys.argv[6]) if len(sys.argv) > 6 else 40
L = ['until-ready', 'fly on', 'rpg mode %s' % mode, 'rpg neural 0', 'rpg sharp 0', 'rpg stats 0']
x, z, y = 500.0, 501.0, 14.0
for f in range(40): L += ['pos %.3f %.3f %.3f' % (x, y, z), 'look 0.3 -0.35', 'wait 1']
k = 0
for i in range(N):
    for f in range(10):
        t = k / 60.0; k += 1
        x = 500 + math.sin(t * 0.35) * 30; z = 501 - t * 3.0; y = 13 + math.sin(t * 0.9) * 3
        yaw = 0.3 + math.sin(t * 0.5) * 1.2; pitch = -0.3 + math.sin(t * 0.7) * 0.18
        L += ['pos %.3f %.3f %.3f' % (x, y, z), 'look %.4f %.4f' % (yaw, pitch), 'wait 1']
    L.append('dump %s/%s%03d.ppm %s' % (ddir, pre, i, what))
L.append('quit')
open(out, 'w').write('\n'.join(L) + '\n')
