# "Wandering the Silhouette Lands": a quiet gameplay theme for Blade Warrior
# Enhanced. A minor, 4/4, 66 bpm, 16 bars that loop: bars 15-16 (E) lead
# back to bar 1. Writes events: time(s) voice midi vel dur(s), same voices as
# score.py: 0 lead, 1 harmony, 2 bass, 3-5 pad, 6 arpeggio, 7 timpani.
import sys
BPM = 66
BEAT = 60.0 / BPM
N = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}

def m(name):
    n, acc, octv = name[0], name[1:-1], int(name[-1])
    return 12 * (octv + 1) + N[n] + (1 if acc == '#' else -1 if acc == 'b' else 0)

ev = []
def add(voice, bar, beat, note, length, vel=100):
    ev.append((((bar - 1) * 4 + beat) * BEAT, voice, m(note), vel, length * BEAT))

def line(voice, bar, notes, vel=100):
    b = 0.0
    for name, ln in notes:
        if name:
            add(voice, bar + int(b // 4), b % 4, name, ln * 0.95, vel)
        b += ln

AM, F, G, EM, E, DM = (['A3', 'C4', 'E4'], ['A3', 'C4', 'F4'], ['B3', 'D4', 'G4'],
                       ['B3', 'E4', 'G4'], ['B3', 'E4', 'G#4'], ['A3', 'D4', 'F4'])
ARP = {  # quarter-note arpeggio: low root, fifth, octave, tenth
    'Am': ['A3', 'E4', 'A4', 'C5'], 'F': ['F3', 'C4', 'F4', 'A4'], 'G': ['G3', 'D4', 'G4', 'B4'],
    'Em': ['E3', 'B3', 'E4', 'G4'], 'E': ['E3', 'B3', 'E4', 'G#4'], 'Dm': ['D3', 'A3', 'D4', 'F4']}
bars = [('Am', AM, 'A1'), ('Am', AM, 'A1'), ('F', F, 'F1'), ('F', F, 'F1'),
        ('G', G, 'G1'), ('Em', EM, 'E1'), ('Am', AM, 'A1'), ('E', E, 'E1'),
        ('Am', AM, 'A1'), ('Am', AM, 'A1'), ('Dm', DM, 'D2'), ('Dm', DM, 'D2'),
        ('F', F, 'F1'), ('G', G, 'G1'), ('E', E, 'E1'), ('E', E, 'E1')]

for i, (name, pad, bass) in enumerate(bars):
    bar = i + 1
    for k, n in enumerate(pad):
        add(3 + k, bar, 0, n, 4, 60)
    add(2, bar, 0, bass, 3.9, 90)
    a = ARP[name]
    for k, s in enumerate([0, 1, 2, 3]):
        add(6, bar, k, a[s], 0.9, 58 if k else 66)

# melody: long, sparse notes (from bar 3); bar 9 is left to the echo
line(0, 3, [('A4', 2), ('C5', 2),
            ('E5', 3), ('D5', 1),
            ('D5', 2), ('B4', 2),
            ('G4', 4),
            ('A4', 2), ('C5', 1), ('E5', 1),
            ('G#4', 4),
            (None, 4),
            ('E5', 2), ('A5', 2),
            ('F5', 3), ('E5', 1),
            ('D5', 4),
            ('C5', 2), ('A4', 2),
            ('B4', 2), ('D5', 2),
            ('E5', 2), ('D5', 1), ('B4', 1),
            ('G#4', 4)], 96)
# harmony: a soft echo of the motif in bar 9, thirds under the end
line(1, 9, [('A4', 2), ('C5', 1), ('E5', 1)], 70)
line(1, 13, [('A4', 4), ('G4', 4), ('G#4', 4), ('B4', 4)], 66)
# timpani: rare, soft
add(7, 1, 0, 'A1', 2, 80)
add(7, 9, 0, 'A1', 2, 80)
add(7, 15, 0, 'E2', 2, 75)

ev.sort()
with open(sys.argv[1] if len(sys.argv) > 1 else 'events_2.txt', 'w') as f:
    for t, v, n, vel, d in ev:
        f.write('%.4f %d %d %d %.4f\n' % (t, v, n, vel, d))
print(len(ev), 'events, loop %.2f s' % (16 * 4 * BEAT))
