import cadquery as cq, math, sys
OUT = sys.argv[1]
# ---------- parameters (match kid_node_case.scad) ----------
batt=(36,65,10); batt_clr=0.6
board_l=52.2; board_w=25.8; pcb_t=1.6; oled_stack=4.0; under_clr=2.5
usb_side=1; usb_z_off=1.6; oled_x=0; oled_win=(26,14); enc_hole=7.3; shaft_len=15
wall=2.6; floor_t=2.0; lid_t=2.4; r_plan=12; r_edge=4; inner_w=55.4; inner_l=72
outer_w=inner_w+2*wall; outer_l=inner_l+2*wall
H=floor_t+batt[2]+batt_clr+under_clr+pcb_t+oled_stack+0.3+lid_t
lid_under=H-lid_t; pcb_top=lid_under-0.3-oled_stack; pcb_bot=pcb_top-pcb_t
split=floor_t+batt[2]+batt_clr+0.8
board_yc=inner_l/2-2.2-board_w/2; knob_y=-14; knob_r=17
batt_y1=inner_l/2-0.5; batt_y0=batt_y1-batt[1]-batt_clr; batt_cy=(batt_y0+batt_y1)/2
corner=[(22,-32.5),(-22,-32.5)]; ears=[(22.8,42.0),(-22.8,42.0)]; lany=[(24.6,48.3),(-24.6,48.3)]
pilot=2.2; clear_d=2.9; cbore_d=5.0
BIG=400

def rrect(w,l,r,h,z=0):
    return cq.Workplane("XY").workplane(offset=z).rect(w,l).extrude(h).edges("|Z").fillet(r)

def hull2(c1,r1,c2,r2,h):
    # convex hull of two circles as a solid
    (x1,y1),(x2,y2)=c1,c2; dx,dy=x2-x1,y2-y1; d=math.hypot(dx,dy)
    a=math.atan2(dy,dx); b=math.acos((r1-r2)/d)
    pts=[]
    def P(c,r,t): return (c[0]+r*math.cos(t), c[1]+r*math.sin(t))
    p1a,p1b=P(c1,r1,a+b),P(c1,r1,a-b); p2a,p2b=P(c2,r2,a+b),P(c2,r2,a-b)
    m1=P(c1,r1,a+math.pi); m2=P(c2,r2,a)
    w=(cq.Workplane("XY").moveTo(*p1a).lineTo(*p2a).threePointArc(m2,p2b)
        .lineTo(*p1b).threePointArc(m1,p1a).close().extrude(h))
    return w

def box_below(z): return cq.Workplane("XY").box(BIG,BIG,z+1,centered=(True,True,False)).translate((0,0,-1))
def box_above(z): return cq.Workplane("XY").box(BIG,BIG,100,centered=(True,True,False)).translate((0,0,z))

# ---------- outer body ----------
body=rrect(outer_w,outer_l,r_plan,H)
for s in (1,-1):
    body=body.union(hull2((s*(outer_w/2-9),inner_l/2+1),9,(s*25,49),4.5,H))
# soften the concave ear joints, then round top/bottom edges
try:
    body=body.edges("|Z").edges(cq.selectors.BoxSelector((-40,30,-1),(40,45,H+1))).fillet(3)
except Exception as e: print("ear joint fillet skipped",e)
for r in (r_edge,3.5,3,2.5,2):
    try:
        body=body.faces(">Z or <Z").edges().fillet(r); print("edge fillet",r); break
    except Exception: pass

cavity=rrect(inner_w,inner_l,r_plan-wall,lid_under-floor_t,floor_t)

def ring(o_in,o_out,h,z):
    a=rrect(inner_w+2*o_out,inner_l+2*o_out,r_plan-wall+o_out,h,z)
    b=rrect(inner_w+2*o_in,inner_l+2*o_in,max(r_plan-wall+o_in,0.5),h+2,z-1)
    return a.cut(b)

def cyl(x,y,z,d,h): return cq.Workplane("XY").workplane(offset=z).center(x,y).circle(d/2).extrude(h)
def cube(x0,y0,z0,dx,dy,dz): return cq.Workplane("XY").box(dx,dy,dz,centered=False).translate((x0,y0,z0))

shell=body.cut(cavity)

# ---------- bottom ----------
bottom=shell.intersect(box_below(split))
lip=ring(-1.3,0.4,2,split)
for p in corner: lip=lip.cut(cyl(p[0],p[1],split-1,(3.6+0.4)*2,5))
bottom=bottom.union(lip)
for p in corner: bottom=bottom.union(cyl(p[0],p[1],0.5,7.2,split-0.5))
fw,fl=batt[0]+batt_clr,batt[1]+batt_clr
frame=(cube(-fw/2-1.2,batt_cy-fl/2-1.2,floor_t-0.1,fw+2.4,fl+2.4,3.1)
       .cut(cube(-fw/2,batt_cy-fl/2,floor_t-1,fw,fl,5))
       .cut(cube(-7,batt_cy+fl/2-4,floor_t+1.5,14,10,5)))
bottom=bottom.union(frame)
for x in (-22,22):
    for y in (board_yc-board_w/2+2.5, board_yc+board_w/2-2.5):
        bottom=bottom.union(cyl(x,y,floor_t-0.1,3.2,pcb_bot-0.1-floor_t+0.1))
for dy in (-5.3,5.3):
    bottom=bottom.union(cube(-inner_w/2-0.5,-10+dy-0.6,floor_t-0.1,5.0,1.2,8.1))
for p in corner+ears:
    bottom=bottom.cut(cyl(p[0],p[1],-1,cbore_d,split-4+1)).cut(cyl(p[0],p[1],-1,clear_d,split+5))
for p in lany: bottom=bottom.cut(cyl(p[0],p[1],-1,4.4,H+2))
bottom=bottom.cut(cube(-outer_w/2-1,-13,floor_t+4.2-1.3,wall+3,6,2.6))

# ---------- lid ----------
lid=shell.intersect(box_above(split))
for sx in (-1,1):
    for sy in (-1,1):
        lid=lid.union(cube(sx*(board_l/2-1.8)-1.2, board_yc+sy*(board_w/2-1.8)-1.2, pcb_top+0.05, 2.4,2.4, lid_under-pcb_top+0.1))
y0=board_yc-board_w/2
hook_prof=[(y0-1.4,lid_under+0.1),(y0-0.2,lid_under+0.1),(y0-0.2,pcb_bot),(y0+0.6,pcb_bot),(y0-0.2,pcb_bot-1.3),(y0-1.4,pcb_bot-1.3)]
for hx in (-14,14):
    hk=cq.Workplane("YZ").workplane(offset=hx-2.5).polyline(hook_prof).close().extrude(5)
    lid=lid.union(hk)
for p in corner: lid=lid.union(cyl(p[0],p[1],split+0.2,7.2,lid_under-split))
lid=lid.cut(ring(-1.5,0.2,2.25,split-0.01))
# OLED window: chamfered opening + recess for clear insert
win=(cq.Workplane("XY").workplane(offset=lid_under-0.1).center(oled_x,board_yc).rect(*oled_win)
     .workplane(offset=lid_t+0.3).rect(oled_win[0]+3.2,oled_win[1]+3.2).loft())
lid=lid.cut(win)
lid=lid.cut(rrect(oled_win[0]+5.2,oled_win[1]+5.2,0.6,1.5,lid_under-0.5).translate((oled_x,board_yc,0)))
# USB-C slot
usb=(cq.Workplane("YZ").workplane(offset=usb_side*(outer_w/2-wall/2)-wall*2)
     .center(board_yc,pcb_top+usb_z_off).slot2D(11.4,5.0,0).extrude(wall*4))
lid=lid.cut(usb)
lid=lid.cut(cyl(0,knob_y,lid_under-1,enc_hole,lid_t+2))
ringcut=cyl(0,knob_y,H-0.6,(knob_r+2.8)*2,1).cut(cyl(0,knob_y,H-1,(knob_r+1.6)*2,3))
lid=lid.cut(ringcut)
for s in (-1,1):
    ch=cq.Workplane("XY").workplane(offset=H-0.6).ellipse(2.6*1.4,2.6).extrude(1).translate((s*21,4.5,0))
    lid=lid.cut(ch)
for p in corner+ears: lid=lid.cut(cyl(p[0],p[1],split-1,pilot,lid_under-split+1+lid_t-1.2))
for p in lany: lid=lid.cut(cyl(p[0],p[1],-1,4.4,H+2))

# ---------- knob ----------
knob_h=14; knob_gap=1.2
fl2=cq.Workplane("XY").circle(12).extrude(knob_h)
for i in range(8):
    a=math.radians(45*i); fl2=fl2.union(cq.Workplane("XY").center(12.4*math.cos(a),12.4*math.sin(a)).circle(4.6).extrude(knob_h))
try: fl2=fl2.edges("|Z").fillet(1.5)
except Exception as e: print("knob cusp fillet skipped",e)
for r in (2,1.5,1):
    try: fl2=fl2.faces(">Z").edges().fillet(r); print("knob top fillet",r); break
    except Exception: pass
try: fl2=fl2.faces("<Z").edges().fillet(0.6)
except Exception: pass
shaft_tip=shaft_len-lid_t-knob_gap
knob=fl2.cut(cyl(0,0,-1,13.5,5.2))
dsh=cyl(0,0,-1,6.15,shaft_tip+1.4).intersect(cube(-3.1,-3.1+(6.15-4.65),-1,6.2,4.65,40))
knob=knob.cut(dsh).cut(cq.Workplane("XY").sphere(7).translate((0,0,knob_h+5.5)))

window=rrect(oled_win[0]+4.8,oled_win[1]+4.8,0.4,1.0)

# ---------- export ----------
cq.exporters.export(bottom,f"{OUT}/kitty_bottom.step")
cq.exporters.export(lid,f"{OUT}/kitty_lid.step")
cq.exporters.export(knob,f"{OUT}/kitty_knob.step")
cq.exporters.export(window,f"{OUT}/kitty_window.step")
asm=(cq.Assembly(name="kitty_node")
     .add(bottom,name="bottom",color=cq.Color(0.72,0.90,0.82))
     .add(lid,name="lid",color=cq.Color(0.80,0.72,0.94))
     .add(knob,name="knob",loc=cq.Location((0,knob_y,H+knob_gap)),color=cq.Color(1.0,0.76,0.66))
     .add(window,name="window",loc=cq.Location((oled_x,board_yc,lid_under-0.5)),color=cq.Color(0.85,0.95,1.0,0.5)))
asm.save(f"{OUT}/kitty_node_assembly.step")
for n,s in (("bottom",bottom),("lid",lid),("knob",knob),("window",window)):
    v=s.val(); print(n, "valid" if v.isValid() else "INVALID", "solids",len(s.solids().vals()), "vol %.0f"%v.Volume())
for s in bottom.solids().vals(): print(" bottom solid vol %.1f"%s.Volume(), s.BoundingBox().center)
