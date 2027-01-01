import html,sys
OUT=sys.argv[1]
C=36; MX=120; MY=64
E_L=["GND","GND","19","20","21","47","48","45","0","35","36","37","38","39","40","41","42","2","1","RX","TX","GND"]
E_R=["GND","5Vin","14","13","12","11","10","9","46","3","8","18","17","16","15","7","6","5","4","RST","3V3","3V3"]
LCD=["VCC","GND","CS","RESET","DC","SDI (MOSI)","SCK","LED","SDO (MISO)","T_CLK","T_CS","T_DIN","T_DO","T_IRQ"]
LP=["GND","DIO4","DIO5","SCK","MISO","MOSI","NSS","GND"]
LZ=["DIO3","DIO2","DIO1","DIO0","RST","3.3V","GND","GND"]
R,K,B,O,P,G,T,M='#d81e1e','#111111','#0a5cff','#e06a00','#8a2be2','#00853e','#008c9e','#d4148c'
# id,group,color,esp,target,points(letter index A=0,row)
W=[
('lv','Screen',R,'3V3','VCC',[(11,10),(10.45,10),(10.45,31.75),(16,31.75),(16,28)]),
('lg','Screen',K,'GND','GND',[(11,30),(15.2,30),(15.2,27),(16,27)]),
('lcs','Screen',B,'GPIO 14','CS',[(11,28),(12,28),(15.3,26),(16,26)]),
('lrs','Screen',O,'GPIO 13','RESET',[(11,27),(12,27),(15.3,25),(16,25)]),
('ldc','Screen',P,'GPIO 12','DC',[(11,26),(12,26),(15.3,24),(16,24)]),
('lmo','Screen',G,'GPIO 11','SDI (MOSI)',[(11,25),(12,25),(15.3,23),(16,23)]),
('lck','Screen',T,'GPIO 10','SCK',[(11,24),(12,24),(15.3,22),(16,22)]),
('lbl','Screen',M,'GPIO 9','LED',[(11,23),(12,23),(15.3,21),(16,21)]),
('lmi','Screen',B,'GPIO 3','SDO (MISO)',[(11,21),(13,21),(15.5,20),(16,20)]),
('tcs','Touch',O,'GPIO 8','T_CS',[(11,20),(14.5,20),(15.5,19.1),(15.5,18),(16,18)]),
('tiq','Touch',P,'GPIO 18','T_IRQ',[(11,19),(15.1,19),(15.1,15),(16,15)]),
('jck','Touch',T,'LCD SCK','T_CLK',[(16,22),(17,22),(17,19),(16,19)]),
('jmo','Touch',G,'LCD SDI','T_DIN',[(16,23),(17.5,23),(17.5,17),(16,17)]),
('jmi','Touch',B,'LCD SDO','T_DO',[(16,20),(18,20),(18,16),(16,16)]),
('r3','LoRa',R,'3V3','3.3V',[(11,9),(11,1.4),(21.1,1.4),(21.1,4),(25,4)]),
('rg','LoRa',K,'GND','GND',[(1,9),(1,.4),(25,.4),(25,2)]),
('rd1','LoRa',M,'GPIO 17','DIO1',[(11,18),(14.7,18),(14.7,13),(22.6,13),(22.6,7),(25,7)]),
('rd0','LoRa',G,'GPIO 16','DIO0',[(11,17),(14.3,17),(14.3,12),(22.1,12),(22.1,6),(25,6)]),
('rrs','LoRa',O,'GPIO 15','RST',[(11,16),(13.9,16),(13.9,11),(21.6,11),(21.6,5),(25,5)]),
('rck','LoRa',T,'GPIO 7','SCK',[(11,15),(13.5,15),(13.5,6),(15,6)]),
('rmi','LoRa',B,'GPIO 6','MISO',[(11,14),(13.1,14),(13.1,5),(15,5)]),
('rmo','LoRa',P,'GPIO 5','MOSI',[(11,13),(12.7,13),(12.7,4),(15,4)]),
('rcs','LoRa',M,'GPIO 4','NSS',[(11,12),(12.3,12),(12.3,3),(15,3)]),
('ov','OLED',R,'3V3','VCC',[(11,10),(10.45,10),(10.45,31.75),(-2.6,31.75),(-2.6,27),(-3,27)]),
('og','OLED',K,'GND','GND',[(1,29),(.5,29),(.1,28.5),(-2.1,28.5),(-2.1,26),(-3,26)]),
('od','OLED',G,'GPIO 21','SDA',[(1,26),(.5,26),(.1,25.5),(-2.1,25.5),(-2.1,25),(-3,25)]),
('oc','OLED',B,'GPIO 2','SCL',[(1,13),(.5,13),(.1,13.5),(-2.6,13.5),(-2.6,24),(-3,24)]),
('jr','Joystick',R,'3V3','10k end 1',[(11,10),(10.45,10),(10.45,31.75),(-7.7,31.75),(-7.7,12),(-6,12)]),
('j1','Joystick',O,'GPIO 1','10k end 2',[(1,12),(.5,12),(.1,11.5),(-2.1,11.5),(-2.1,12),(-3,12)]),
('jj','Joystick',O,'10k end 2','Joystick 2',[(-3,12),(-3,10)]),
('jg','Joystick',K,'GND','Joystick 1',[(1,9),(.5,9),(.1,8.5),(-2.1,8.5),(-2.1,9),(-3,9)]),
]
# sanity: every endpoint lands on the named pin
pins={}
for i,n in enumerate(E_L): pins[(1,30-i)]=('E',n)
for i,n in enumerate(E_R): pins[(11,30-i)]=('E',n)
for i,n in enumerate(LCD): pins[(16,28-i)]=('L',n)
for i,n in enumerate(LP): pins[(15,9-i)]=('R',n)
for i,n in enumerate(LZ): pins[(25,9-i)]=('R',n)
EXT={(-3,27):'VCC',(-3,26):'GND',(-3,25):'SDA',(-3,24):'SCL',(-6,12):'10k end 1',(-3,12):'10k end 2',(-3,10):'Joystick 2',(-3,9):'Joystick 1'}
for k,n in EXT.items(): pins[k]=('X',n)
for w in W:
    a=pins[w[5][0]][1]; b=pins[w[5][-1]][1]
    assert b==w[4],(w,b)
    if w[0]=='jj': continue
    assert a==w[3].replace('GPIO ','') or w[3].startswith('LCD') and a.startswith(w[3][4:]),(w,a)
def hits(a,b):
    out=0
    for (p,q) in zip(a,a[1:]):
        for (r,s) in zip(b,b[1:]):
            d=lambda o,u,v:(u[0]-o[0])*(v[1]-o[1])-(u[1]-o[1])*(v[0]-o[0])
            if d(p,q,r)*d(p,q,s)<0 and d(r,s,p)*d(r,s,q)<0: out+=1
    return out
print('crossings',[(W[i][0],W[j][0]) for i in range(len(W)) for j in range(i) if hits(W[i][5],W[j][5])])
def hole(p):
    if p[0]<0: return 'OLED' if p[1]>20 else 'Resistor' if p[1]==12 else 'Joystick'
    return 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'[p[0]]+str(p[1])
def svg(mir):
    PAD=8.6*C
    X=lambda i: MX+((25-i)*C if mir else i*C+PAD-60)
    Y=lambda r: MY+(31-r)*C
    w=MX*2+25*C+PAD-60; h=MY+31*C+50
    s=[f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" role="img" aria-label="Wiring, {"solder" if mir else "component"} side" font-family="Figtree,Arial,sans-serif">']
    s.append(f'<rect width="{w}" height="{h}" fill="#fff"/><rect x="{min(X(0),X(25))-26}" y="{MY-34}" width="{25*C+52}" height="{31*C+34}" rx="10" fill="#e3efe6" stroke="#1d6b3f" stroke-width="3"/>')
    def box(a,b,t,bm,name):
        x=min(X(a),X(b)); s.append(f'<rect x="{x}" y="{Y(t)}" width="{abs(X(a)-X(b))}" height="{Y(bm)-Y(t)}" rx="8" fill="#fff" fill-opacity=".75" stroke="#7d8f84" stroke-dasharray="7 5"/>')
        if name: s.append(f'<text x="{x+abs(X(a)-X(b))/2}" y="{(Y(t)+Y(bm))/2}" text-anchor="middle" font-size="24" font-weight="800" fill="#53635a">{name}</text>')
    box(-2.7,-7.2,28.2,22.8,''); box(-2.7,-7.2,10.7,8.3,'')
    for t,i,row,z in (('0.96&quot; OLED',-5,23,18),('Joystick',-5.3,9.3,20),('Use the OLED or the',-5.1,21.7,14),('touch screen, not both',-5.1,21.1,14)): s.append(f'<text x="{X(i)}" y="{Y(row)}" text-anchor="middle" font-size="{z}" font-weight="800" fill="#53635a">{t}</text>')
    s.append(f'<path d="M{X(-3)} {Y(12)}L{X(-6)} {Y(12)}" stroke="#53635a" stroke-width="4"/><rect x="{min(X(-3.8),X(-5.2))}" y="{Y(12)-13}" width="{1.4*C}" height="26" rx="6" fill="#f3d9a4" stroke="#53635a" stroke-width="2"/><text x="{X(-4.5)}" y="{Y(12)+6}" text-anchor="middle" font-size="16" font-weight="800" fill="#111">10k</text>')
    box(.45,11.55,30.6,8.4,'ESP32-S3'); box(14.5,25.5,9.6,1.6,'')
    s.append(f'<text x="{X(20)}" y="{Y(8)}" text-anchor="middle" font-size="20" font-weight="800" fill="#53635a">Ra-02 LoRa</text>')
    s.append(f'<text x="{X(22.7)}" y="{Y(29.6)}" text-anchor="middle" font-size="20" font-weight="800" fill="#53635a">Screen socket</text>')
    s.append(f'<text x="{X(6)}" y="{Y(29.7)}" text-anchor="middle" font-size="16" fill="#53635a">USB end</text>')
    for r in range(1,32):
        for i in range(26):
            if (i,r) not in pins: s.append(f'<circle cx="{X(i)}" cy="{Y(r)}" r="4" fill="none" stroke="#a9bfb0" stroke-width="1.5"/>')
        x=X(0)+(44 if mir else -44); s.append(f'<text x="{x}" y="{Y(r)+4}" text-anchor="middle" font-size="12" fill="#53635a">{r}</text>')
    for i in range(26): s.append(f'<text x="{X(i)}" y="20" text-anchor="middle" font-size="13" fill="#53635a">{chr(65+i)}</text>')
    for id,g,c,a,b,p in W:
        d='M'+' L'.join(f'{X(x):.1f} {Y(y):.1f}' for x,y in p)
        case='' if id in('ov','jr') else f'<path d="{d}" fill="none" stroke="#fff" stroke-width="8" stroke-linejoin="round"/>'   # branches of the 3V3 wire
        s.append(f'<g class="w" data-w="{id}">{case}<path d="{d}" fill="none" stroke="{c}" stroke-width="4.5" stroke-linejoin="round"/></g>')
    for j in ((10.45,31.75),(-2.6,31.75)): s.append(f'<circle cx="{X(j[0])}" cy="{Y(j[1])}" r="6" fill="{R}"/>')
    used={w[5][0]:w[2] for w in W}|{w[5][-1]:w[2] for w in W}
    for (i,r),(m,n) in pins.items():
        if m=='X':
            s.append(f'<circle cx="{X(i)}" cy="{Y(r)}" r="8" fill="{used[(i,r)]}" stroke="#fff" stroke-width="2"/>')
            n={12:'',10:'2',9:'1'}.get(r,n)
            s.append(f'<text x="{X(i-.45)}" y="{Y(r)+5}" text-anchor="{"start" if mir else "end"}" font-size="15" font-weight="800" fill="#111">{n}</text>')
            continue
        u=(i,r) in used; col=used.get((i,r),'#8b9a90')
        s.append(f'<circle cx="{X(i)}" cy="{Y(r)}" r="8" fill="{col}" stroke="#fff" stroke-width="2"/>')
        side={1:1,11:-1,16:1,15:1,25:1}[i]; off={1:.45,11:.75,16:2.4,15:.45,25:1.3 if False else .6}[i]
        if i==25: off=.95
        x=X(i+side*off); right=(side>0)!=mir
        s.append(f'<text x="{x}" y="{Y(r)+5}" text-anchor="{"start" if right else "end"}" font-size="15" font-weight="{800 if u else 400}" fill="{"#111" if u else "#66756c"}">{html.escape(n)}</text>')
    s.append('</svg>'); return ''.join(s).replace('<text ','<text paint-order="stroke" stroke="#f4f9f5" stroke-width="5" stroke-linejoin="round" ')
rows=''
for g in ('Screen','Touch','LoRa','OLED','Joystick'):
    rows+=f'<table><tbody><tr class="g"><th colspan="4">{g}</th></tr>'
    for id,gg,c,a,b,p in W:
        if gg==g: rows+=f'<tr data-w="{id}"><td><input type="checkbox" id="c-{id}" aria-label="{a} to {b} soldered"></td><td><button style="--c:{c}">{a}</button></td><td>{b}</td><td>{hole(p[0])} → {hole(p[-1])}</td></tr>'
    rows+='</tbody></table>'
page=f'''<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>ESP32-S3 mesh radio wiring</title>
<meta name="description" content="Wiring diagram for an ESP32-S3 N16R8, 2.8 inch SPI touch screen or 0.96 inch OLED with a 5-way joystick, and Ra-02 SX1278 LoRa module on perfboard, for Meshtastic and MeshCore. Switch between solder side and component side, tap a wire to highlight it, and tick wires off as they are soldered.">
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Figtree:wght@400;800&display=swap">
<style>:root{{color-scheme:light}}*{{box-sizing:border-box;min-width:0}}body{{margin:0;background:#fff;color:#111;font:16px/1.5 Figtree,Arial,sans-serif}}
header,main{{max-width:1240px;margin:auto;padding:20px 16px}}header{{padding-bottom:0}}h1{{font-size:34px;line-height:1.05;margin:0 0 8px}}h2{{font-size:22px;margin:28px 0 8px}}p{{max-width:68ch;margin:0 0 12px}}
.b{{display:flex;flex-wrap:wrap;gap:8px;margin:12px 0}}.b button{{min-height:44px;padding:0 18px;border:2px solid #111;border-radius:22px;background:#fff;color:#111;font:800 16px Figtree,Arial,sans-serif;cursor:pointer}}.b button[aria-pressed=true]{{background:#111;color:#fff}}
main{{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);gap:28px}}#d,.t{{grid-column:1/-1}}#d{{overflow-x:auto}}.t{{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,330px),1fr));gap:8px 28px;align-items:start}}svg{{width:100%;height:auto;display:block}}.w{{cursor:pointer}}.sel .w:not(.on){{opacity:.13}}
table{{border-collapse:collapse;width:100%}}td,th{{text-align:left;padding:2px 6px;border-bottom:1px solid #ddd}}.g th{{padding-top:14px;font-size:18px}}td button{{border:0;border-left:8px solid var(--c);background:none;color:#111;font:800 15px Figtree,Arial,sans-serif;min-height:36px;padding:0 8px;cursor:pointer;white-space:nowrap}}td:last-child{{white-space:nowrap}}tr.on{{background:#fff1b8}}input{{width:22px;height:22px}}li{{margin-bottom:8px}}ul{{padding-left:20px}}
@media(max-width:900px){{main{{grid-template-columns:minmax(0,1fr)}}#d svg{{min-width:900px}}}}@media print{{.b{{display:none}}}}</style></head><body>
<header><h1>ESP32-S3 mesh radio wiring</h1><p>One wiring for both Meshtastic and MeshCore, with either the touch screen or the OLED and joystick. The solder side is mirrored to match what you see with the board flipped over and USB at the top.</p>
<div class="b"><button id="v1" aria-pressed="true">Solder side</button><button id="v2" aria-pressed="false">Component side</button><button id="all">Show all wires</button></div></header>
<main><div id="d"><div id="s1">{svg(True)}</div><div id="s2" hidden>{svg(False)}</div></div>
<div class="t">{rows}</div>
<section><h2>Before you power it</h2><ul>
<li><b>Attach the 433 MHz antenna</b> before any power. Transmitting without one can damage the Ra-02.</li>
<li><b>LoRa runs on 3.3 V only.</b> Never connect it to 5Vin.</li>
<li><b>Screen goes in face up</b>, with its VCC pin at the USB end (hole Q28). Reversed, power lands on the wrong pins.</li>
<li><b>Check the backlight current</b> with a meter between 3V3 and LED. If it is above 20 mA, wire LED to 3V3 instead of GPIO 9.</li>
<li><b>Test 3V3 to GND</b> for a short with the modules unplugged, then check each wire end to end.</li>
<li>Fit a 100 µF and a 100 nF capacitor between 3.3V and GND at the LoRa socket.</li></ul></section>
<section><h2>OLED and joystick</h2><ul>
<li>They are drawn beside the board. Place them where they suit you; only the connections matter.</li>
<li><b>Use one screen at a time.</b> Unplug the power before swapping. If both are connected, the touch screen is used.</li>
<li><b>Go by the labels printed on the OLED.</b> The pin order varies, and swapping VCC and GND can destroy it.</li>
<li><b>OLED and joystick use 3.3 V only</b>, never 5Vin.</li>
<li>The two joystick wires can go either way round. If RIGHT and the centre get mixed up, use 47k instead of 10k, then hold LEFT for 5 seconds in the menu to set it up again.</li></ul></section>
<section><h2>Pins to leave alone</h2><ul><li><b>35, 36, 37</b>: used by the N16R8 memory.</li><li><b>19, 20</b>: USB. <b>RX, TX</b>: serial log.</li><li><b>0</b>: BOOT button, handy as the menu and firmware-select button.</li><li><b>45, 46</b>: read at power-up.</li></ul></section></main>
<script>{{const $=s=>document.querySelectorAll(s),d=document.getElementById('d');let cur='';
const pick=i=>{{cur=i===cur?'':i;d.classList.toggle('sel',!!cur);$('[data-w]').forEach(e=>e.classList.toggle('on',e.dataset.w===cur))}};
$('.w').forEach(e=>e.addEventListener('click',()=>pick(e.dataset.w)));$('td button').forEach(e=>e.addEventListener('click',()=>pick(e.closest('tr').dataset.w)));
document.getElementById('all').addEventListener('click',()=>{{cur='';pick('')}});
const view=n=>{{for(const k of[1,2]){{document.getElementById('s'+k).hidden=k!==n;document.getElementById('v'+k).setAttribute('aria-pressed',k===n)}}}};
document.getElementById('v1').addEventListener('click',()=>view(1));document.getElementById('v2').addEventListener('click',()=>view(2));
$('input').forEach(e=>{{try{{e.checked=localStorage.getItem(e.id)==='1'}}catch{{}}e.addEventListener('change',()=>{{try{{localStorage.setItem(e.id,e.checked?'1':'0')}}catch{{}}}})}})}}</script></body></html>'''
open(OUT+'/wiring.html','w').write(page); open(OUT+'/wiring-solder-side.svg','w').write(svg(True))
