#!/usr/bin/env python3
"""Plugin-Kern und Extension im echten Gespraech, Bitwig ist nachgespielt (extension/test/Sim.java)."""
import subprocess, sys, time, random, os
probe, classpath = sys.argv[1], sys.argv[2]
env = {k: v for k, v in os.environ.items() if 'JAVA' not in k}
class P:
    def __init__(s, *cmd): s.p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1, env=env)
    def send(s, line): s.p.stdin.write(line + '\n'); s.p.stdin.flush()
    def ask(s, line, word):
        if line: s.send(line)
        while True:
            l = s.p.stdout.readline()
            if not l: raise SystemExit(f'{s.p.args[0]} beendet: {s.p.wait()}')
            l = l.rstrip('\n')
            if l.startswith(word): return l[len(word):].strip()
            print('   ', l); log.append(l)
log = []; bad = 0
def check(what, got, want=True):
    global bad
    ok = got == want
    def brief(a, b):                              # von langen Notenlisten nur den Unterschied zeigen
        if type(a) != type(b): return a
        if isinstance(a, tuple) and len(a) == len(b): return tuple(brief(x, y) for x, y in zip(a, b))
        if isinstance(a, list): return ['...'] + [x for x in a if x not in b]
        if isinstance(a, str) and len(a) > 60: return '... ' + ' '.join(x for x in a.split() if x not in b.split())
        return a
    if not ok: got, want = brief(got, want), brief(want, got)
    print(('ok  ' if ok else 'FEHLER ') + what + ('' if ok else f'\n      ist  {got}\n      soll {want}')); bad += not ok
def notes(t): return sorted(tuple(map(int, x.split(':'))) for x in t.split()[1:])
sim = P('java', '-cp', classpath, 'Sim'); sim.ask(None, 'READY')
plug = P(probe)
slow = float(os.environ.get('SLOW', 1))           # Leihrechner stocken gern
def settle(t=.9): time.sleep(t * slow)
def same(what, scene=0):
    a, b = sim.ask(f'dump {scene}', 'DUMP'), plug.ask('out', 'DUMP')
    n = [x for x in notes(a) if x[1] < float(a.split()[0]) * 4]
    check(what, (float(a.split()[0]), n), (float(b.split()[0]), notes(b)))

names = ['TR8 Kick Long Decay','TR8 Rimshot','TR8 Snare Snappy','TR8 Handclap',None,'TR8 Low Conga','TR8 Closed Hihat Short','TR8 Mid Conga','TR8 Pedal Hihat','TR8 High Conga','TR8 Open Hihat Medium',None,'TR8 Cowbell','TR8 Cymbal','TR8 Maracas','TR8 Clave']
for i, n in enumerate(names): sim.send(f'pad {i} {n}' if n else f'pad {i}')
settle(1.5)
s = plug.ask('state', 'STATE')
check('verbunden, noch kein Clip', s.split()[0], '3')
check('Namen gelesen und gekuerzt', s.split('|')[1:17], ['KICK LONG' if 0 else 'Kick Long','Rimshot','Snare','Handclap','-','Low Conga','Cl HH Short','Mid Conga','Pedal Hihat','High Conga','Op HH Med','-','Cowbell','Cymbal','Maracas','Clave'])

sim.send('select 0'); settle(.3); plug.send('create'); settle()
check('Clip im leeren Slot angelegt', plug.ask('state', 'STATE').split()[:2], ['4', '32'])
for x in range(0, 32, 4): plug.send(f'set 0 {x} 120')
for x in range(32): plug.send(f'set 6 {x} 71')
settle(); same('gezeichnete Noten liegen im Clip')
sim.ask('writes', 'WRITES'); settle(); check('danach Ruhe auf der Leitung', sim.ask('writes', 'WRITES'), '0')

sim.send('note 2 4 110 0.25'); sim.send('note 0 8 0 0'); settle()
check('von Hand gemalt: im Grundstoff', (2, 4, 110) in notes(plug.ask('base', 'DUMP')))
check('von Hand geloescht: aus dem Grundstoff', (0, 8, 120) not in notes(plug.ask('base', 'DUMP')))
plug.send('undo'); settle(); check('UNDO holt sie zurueck', (0, 8, 120) in notes(sim.ask('dump 0', 'DUMP'))); same('Clip folgt dem UNDO')

plug.send('rule 6 0 5 4 14 10'); settle()
b = notes(sim.ask('dump 0', 'DUMP')); check('Regel: sechs Gaeste in der Open Hat', [x for x in b if x[0] == 10], [(10, i, 85) for i in (3, 8, 13, 18, 23, 28)]); same('Clip = was klingt')
check('Grundstoff unveraendert', len([x for x in notes(plug.ask('base', 'DUMP')) if x[0] == 6]), 32)
sim.send('note 6 1 0 0'); settle(); same('Hand und Regel zusammen: Zaehlung verschiebt sich')
check('... nur eine Note weniger im Grundstoff', len([x for x in notes(plug.ask('base', 'DUMP')) if x[0] == 6]), 31)

random.seed(3)
for i in range(300): plug.send(f'set {random.randrange(16)} {random.randrange(32)} {random.choice([0, 40, 90, 127])}')
settle(1.2); same('300 schnelle Aenderungen, Echos kommen verspaetet')
before = plug.ask('base', 'DUMP')
for i in range(40): plug.send(f'set 3 5 {1 + i * 3}'); time.sleep(.012)
settle(1); check('Ziehen an der Velocity bleibt beim letzten Wert', (3, 5, 118) in notes(plug.ask('base', 'DUMP'))); same('Clip auch')

plug.send('steps 26'); settle(); check('Laenge 13/8 im Clip', sim.ask('dump 0', 'DUMP').split()[0], '6.5')
sim.send('len 4'); settle(); check('Laenge in Bitwig geaendert', plug.ask('state', 'STATE').split()[1], '16'); same('Inhalt stimmt')
sim.send('len 8'); settle(); same('wieder laenger')

one = plug.ask('out', 'DUMP'); r1 = plug.ask('rules', 'RULES')
sim.send('clip 1 4'); sim.send('select 1'); settle()
check('anderer Clip ist leer und ohne Regeln', (plug.ask('out', 'DUMP'), plug.ask('rules', 'RULES')), ('4', '0'))
check('erster Clip blieb dabei heil', notes(sim.ask('dump 0', 'DUMP')), notes(one))
plug.send('set 0 0 100'); settle(); same('zweiter Clip beschrieben', 1)
sim.send('select 0'); settle(); check('zurueck: Noten und Regeln wieder da', (plug.ask('out', 'DUMP'), plug.ask('rules', 'RULES')), (one, r1))
sim.send('select 5'); settle(.5); sim.send('move 0 7'); sim.send('select 7'); settle()
check('Clip in andere Szene geschoben: Regeln kommen mit', (plug.ask('out', 'DUMP'), plug.ask('rules', 'RULES')), (one, r1))
for i in range(12): sim.send(f'select {[7, 1][i % 2]}'); time.sleep(.03)
settle(1); sim.send('select 7'); settle(); check('hektisches Umschalten schadet nicht', (plug.ask('out', 'DUMP'), notes(sim.ask('dump 7', 'DUMP'))), (one, notes(one)))
check('... auch dem anderen nicht', notes(sim.ask('dump 1', 'DUMP')), [(0, 0, 100)])

sim.send('late 400'); sim.send('select 1'); settle(1.2); sim.send('select 7'); settle(1.4); sim.send('late 10')
check('Laenge trifft verspaetet ein: nichts wird gekuerzt', (plug.ask('out', 'DUMP'), plug.ask('rules', 'RULES'), notes(sim.ask('dump 7', 'DUMP')), sim.ask('dump 1', 'DUMP')), (one, r1, notes(one), '4.0 0:0:100'))
plug.ask('save', 'SAVED'); plug.send('set 0 1 50'); plug.ask('load', 'LOADED'); settle(); 
plug.send('own Bass'); settle(.3); check('fremde Spur gewaehlt', plug.ask('state', 'STATE').split()[0], '1')
sim.ask('writes', 'WRITES'); plug.send('set 0 2 99'); settle(.4); check('... dann wird nichts geschrieben', sim.ask('writes', 'WRITES'), '0')
plug.send('own Drums'); settle(.4); same('eigene Spur wieder da', 7)

sim.send('pad 0 Kick 2'); sim.send('meter 7 8'); sim.send('play 5'); sim.send('opt When two notes meet=Guest wins'); sim.send('opt Light: hue=205'); settle(.4)
s = plug.ask('state', 'STATE'); check('Name, Taktart, Abspielposition', (s.split('|')[1], s.split()[2], s.split()[3] in ('5', '6', '7')), ('Kick 2', '7/8', True)); check('Einstellung kommt an', plug.ask('look lightHue', 'LOOK'), '205')
sim.p.kill(); settle(.8); check('Bitwig weg wird bemerkt', plug.ask('state', 'STATE').split()[0], '0')
plug.p.stdin.close(); check('Plugin beendet sich sauber', plug.p.wait(5), 0)
check('keine Fehler im Protokoll von Bitwig', [l for l in log if 'ERROR' in l or 'Exception' in l], [])
print('Alles in Ordnung' if not bad else f'{bad} Fehler'); sys.exit(bad > 0)
