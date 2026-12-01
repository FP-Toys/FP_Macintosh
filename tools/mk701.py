# Builds a bootable System 7.0.1 disk with the desk accessories (Puzzle...)
import sys, machfs
tools_p, tidbits_p, out_p, size_kb = sys.argv[1:5]
def load(p):
    v = machfs.Volume(); v.read(open(p, 'rb').read()); return v
tools, tidbits = load(tools_p), load(tidbits_p)
v = machfs.Volume(); v.name = 'Mac 7.0.1'
sf = v['System Folder'] = tools['System Folder']
v['TeachText'] = tidbits['TeachText']
v['Disk First Aid'] = tools['Disk First Aid']
ami = sf['Apple Menu Items'] = machfs.Folder()
for n in ['Alarm Clock', 'Calculator', 'Chooser', 'Key Caps', 'Note Pad', 'Puzzle', 'Scrapbook']:
    ami[n] = tidbits['Desk Accessories'][n]
sf['Scrapbook File'] = tidbits['Desk Accessories']['Scrapbook File']
cp = sf['Control Panels'] = machfs.Folder()
for n in ['General Controls', 'Mouse', 'Keyboard', 'Sound', 'Views', 'Labels', 'Memory', 'Startup Disk']:
    cp[n] = tidbits['Control Panels'][n]
img = v.write(size=int(size_kb) * 1024)
assert img[:2] == b'LK', 'not bootable'
open(out_p, 'wb').write(img)
print('ok', out_p, len(img))
