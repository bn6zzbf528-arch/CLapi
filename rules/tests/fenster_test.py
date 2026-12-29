#!/usr/bin/env python3
"""Das fertige Plugin mit echtem Fenster gegen die echte Extension (nur Mac): fenster_test.py <window_test> <Rules.clap> <classpath> <bild.png>"""
import subprocess, sys, time
exe, clap, cp, png = sys.argv[1:5]
sim = subprocess.Popen(['java', '-cp', cp, 'Sim'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
def send(l): sim.stdin.write(l + '\n'); sim.stdin.flush()
def until(word):
    while True:
        l = sim.stdout.readline()
        if not l: raise SystemExit('Extension beendet')
        if l.startswith(word): return l.strip()
        print('   ', l.rstrip())
until('READY')
names = ['Kick', 'Rimshot', 'Snare Tight', 'Clap', 'Snare Brush', 'Floor Tom', 'Closed Hat', 'Low Tom', 'Pedal Hat', 'Mid Tom', 'Open Hat', 'High Tom', 'Cowbell', 'Crash Cymbal', None, 'Ride Cymbal']
for i, n in enumerate(names): send(f'pad {i} {n}' if n else f'pad {i}')
send('clip 0 8'); send('select 0'); time.sleep(.2)
for x in range(32):
    send(f'note 6 {x} {[100, 60, 80, 60][x % 4]} 0.25')
    if x % 4 == 0: send(f'note 0 {x} 120 0.25')
    if x % 8 == 4: send(f'note 2 {x} 118 0.25')
send('play 6'); time.sleep(1)
r = subprocess.run([exe, clap, png], timeout=90).returncode
send('dump 0'); d = until('DUMP')
ok = ' 1:3:89' in d
print('ok  Klick im Fenster liegt im Clip' if ok else 'FEHLER Note fehlt im Clip: ' + d)
send('quit'); sys.exit(r or not ok)
