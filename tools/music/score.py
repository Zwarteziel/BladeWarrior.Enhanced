# "The Silhouette Lands": a slow, dark title theme for Blade Warrior Enhanced.
# D minor, 4/4, 72 bpm, 12 bars that loop: bar 12 (A7) leads back to bar 1. Writes events.txt: time(s) voice midi vel dur(s)
# Voices: 0 lead, 1 harmony, 2 bass, 3-5 pad, 6 arpeggio, 7 timpani.
import sys, os
VARIANT = os.environ.get('VARIANT', 'orig')   # ending into the loop: orig, v1 (long notes), v2 (fade out)
BPM = 72
BEAT = 60.0 / BPM
N = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}

def m(name):                      # 'D5', 'Bb4', 'C#5' -> midi
    n, acc, octv = name[0], name[1:-1], int(name[-1])
    v = 12 * (octv + 1) + N[n]
    return v + (1 if acc == '#' else -1 if acc == 'b' else 0)

ev = []
def add(voice, bar, beat, note, length, vel=100):
    t = ((bar - 1) * 4 + beat) * BEAT
    ev.append((t, voice, m(note), vel, length * BEAT))

def line(voice, bar, notes, vel=100):
    """notes: list of (name or None, beats)"""
    b = 0.0
    for name, ln in notes:
        if name:
            add(voice, bar + int(b // 4), b % 4, name, ln * 0.95, vel)
        b += ln

# chords per bar (pad voicings and arpeggio tones)
chords = {
    1: ('Dm', ['A3', 'D4', 'F4'], ['D4', 'F4', 'A4', 'D5']),
    2: ('Dm', ['A3', 'D4', 'F4'], ['D4', 'F4', 'A4', 'D5']),
    3: ('Dm', ['A3', 'D4', 'F4'], ['D4', 'F4', 'A4', 'D5']),
    4: ('Bb', ['Bb3', 'D4', 'F4'], ['Bb3', 'D4', 'F4', 'Bb4']),
    5: ('C',  ['C4', 'E4', 'G4'], ['C4', 'E4', 'G4', 'C5']),
    6: ('Dm', ['A3', 'D4', 'F4'], ['D4', 'F4', 'A4', 'D5']),
    7: ('Gm', ['Bb3', 'D4', 'G4'], ['G3', 'Bb3', 'D4', 'G4']),
    8: ('A',  ['A3', 'C#4', 'E4'], ['A3', 'C#4', 'E4', 'A4']),
    9: ('Bb', ['Bb3', 'D4', 'F4'], ['Bb3', 'D4', 'F4', 'Bb4']),
    10: ('C', ['C4', 'E4', 'G4'], ['C4', 'E4', 'G4', 'C5']),
    11: ('Dm', ['A3', 'D4', 'F4'], ['D4', 'F4', 'A4', 'D5']),
    12: ('A7', ['G3', 'C#4', 'E4'], ['A3', 'C#4', 'E4', 'G4']),   # leads back to bar 1
}
if VARIANT in ('v1', 'v2'):   # dreamy: Bbmaj7, then Asus4 -> A, harp an octave up
    chords[11] = ('Bbmaj7', ['A3', 'D4', 'F4'], ['D5', 'F5', 'A5', 'D6'])
    chords[12] = ('Asus4', ['A3', 'D4', 'E4'], ['A4', 'D5', 'E5', 'A5'])
bass = {1: 'D2', 2: 'D2', 3: 'D2', 4: 'Bb1', 5: 'C2', 6: 'D2', 7: 'G1', 8: 'A1', 9: 'Bb1', 10: 'C2', 11: 'D2', 12: 'A1'}
if VARIANT in ('v1', 'v2'):
    bass[11] = 'Bb1'

for bar, (_, pad, arp) in chords.items():
    if VARIANT in ('v1', 'v2') and bar == 12:   # Asus4 for two beats, then A
        for i, n in enumerate(pad):
            add(3 + i, bar, 0, n, 2, 64)
        for i, n in enumerate(['A3', 'C#4', 'E4']):
            add(3 + i, bar, 2, n, 2, 64)
        continue_pad = False
    else:
        for i, n in enumerate(pad):
            add(3 + i, bar, 0, n, 4, 70)
    add(2, bar, 0, bass[bar], 3.8, 100)
    if True:                       # eighth-note arpeggio: up and down
        seq = [0, 1, 2, 3, 2, 1, 2, 1]
        for k, s in enumerate(seq):
            note = arp[s]
            if VARIANT in ('v1', 'v2') and bar == 12 and k >= 4 and note.startswith('D'):
                note = 'C#' + note[1:]          # Asus4 resolves to A
            soft = VARIANT in ('v1', 'v2') and bar >= 11
            add(6, bar, k * 0.5, note, 0.45 if not soft else 0.9, (45 if k % 2 else 55) if soft else (55 if k % 2 else 70))

# lead melody (bars 3-12)
line(0, 3, [('D5', 2), ('F5', 1), ('E5', 1),
            ('D5', 1.5), ('C5', 0.5), ('Bb4', 2),
            ('C5', 1), ('D5', 1), ('E5', 1), ('G5', 1),
            ('F5', 3), ('E5', 1),
            ('D5', 2), ('G5', 1), ('F5', 1),
            ('E5', 1.5), ('D5', 0.5), ('C#5', 2),
            ('D5', 1), ('F5', 1), ('E5', 1), ('G5', 1),
            ('A5', 2), ('G5', 1), ('E5', 1),
            ] + ([('D5', 2), ('A4', 2), ('E5', 2), ('C#5', 2)] if VARIANT == 'orig' else
                 [('D5', 4), ('E5', 4)] if VARIANT == 'v1' else
                 [('D5', 2), ('F5', 2), (None, 4)]), 110)
# harmony: thirds/sixths under the second phrase (bars 7-12)
line(1, 7, [('Bb4', 2), ('D5', 1), ('D5', 1),
            ('C#5', 1.5), ('A4', 0.5), ('A4', 2),
            ('Bb4', 1), ('D5', 1), ('C5', 1), ('E5', 1),
            ('F5', 2), ('E5', 1), ('C5', 1),
            ] + ([('F4', 2), ('F4', 2), ('A4', 2), ('G4', 2)] if VARIANT == 'orig' else
                 [('A4', 4), ('A4', 4)] if VARIANT == 'v1' else
                 [('A4', 4), (None, 4)]), 80)
# timpani: a dull D on the first beat of some bars, a roll into the end
for bar in (1, 3, 5, 7, 9, 11):
    add(7, bar, 0, 'D2', 1.5, 110)
add(7, 8, 3, 'A1', 1, 90)
add(7, 10, 3, 'A1', 0.5, 80)
add(7, 10, 3.5, 'A1', 0.5, 90)
if VARIANT == 'orig':
    add(7, 12, 0, 'A1', 2, 100)    # a roll on A back into the start
    add(7, 12, 3, 'A1', 0.5, 80)
    add(7, 12, 3.5, 'A1', 0.5, 95)
else:
    add(7, 12, 0, 'A1', 3, 75)     # one soft stroke

ev.sort()
with open(sys.argv[1] if len(sys.argv) > 1 else 'events.txt', 'w') as f:
    for t, v, n, vel, d in ev:
        f.write('%.4f %d %d %d %.4f\n' % (t, v, n, vel, d))
print(len(ev), 'events, %.1f s' % (12 * 4 * BEAT))
