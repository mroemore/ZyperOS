#!/usr/bin/env python3
"""Build the TrimUI Smart Pro in Blender, beside the Pixel 2, the Brick and the R36S.

blender --background --python tools/build-smartpro-model.py -- [--render]

Source dimensions: the published outline (188 wide x 80 tall x 17 deep mm)
and the key places measured on the line drawing in TrimUI's user manual, the
same numbers src/device/smartpro_model.c and src/tourdevice.c's Smart Pro art
draw the launcher's own Smart Pro with (the tutorial and the Controls tab):
the glass, the picture, the d-pad, A B X Y, the two sticks in their light
rings, MENU, SELECT and START, the speaker grilles, and on the top edge L and
R toward the front with L2 and R2 behind them, POWER, the USB-C port and the
volume keys. The drawing is reference only: nothing is traced from it, and
none of TrimUI's marks is on the model. This is a visual reconstruction, not
manufacturer CAD or a printable part. Like the launcher's art, the body is
one block with rounded ends: the grips on its back are not measured, so they
are not drawn.

Blender coordinates, as tools/build-pixel2-model.py's: x right, -y front,
z up, millimetres, the body's middle at the origin (the launcher's art uses
the same x, y and z). glTF export converts to y-up. The editable .blend and
review renders go in build/smartpro-model/; the deployment asset goes in
site/models/smartpro.glb. --render also draws the poster and its thumbnail
in the Pixel 2 poster's pose and scale (8.807 px a millimetre), with the
Smart Pro's home (res/readme/smartpro/systems.png, the Pixel 2's README shot
as the Smart Pro draws it, 16:9) on its screen, or SMARTPRO_SCREEN, and the
music section's picture, its Now Playing on the screen.
"""
import math
import sys
import os
from pathlib import Path
import bpy
from mathutils import Vector, Matrix

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build/smartpro-model'
OUT.mkdir(parents=True, exist_ok=True)
bpy.ops.object.select_all(action='SELECT')
bpy.ops.object.delete(use_global=False)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
scene.unit_settings.scale_length = 0.001
objects = []
STUDIO = float(os.environ.get('STUDIO', '1.0'))

def linear(c):
    return c / 12.92 if c < .04045 else ((c + .055) / 1.055) ** 2.4

def material(name, color, metal=0, rough=.4):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes.get('Principled BSDF')
    rgb = tuple(linear(int(color[i:i+2],16)/255) for i in (0,2,4))
    p.inputs['Base Color'].default_value = (*rgb,1)
    p.inputs['Metallic'].default_value = metal
    p.inputs['Roughness'].default_value = rough
    m.diffuse_color = (*rgb,1)
    return m

def coated(m, weight=.5, rough=.15):
    p=m.node_tree.nodes.get('Principled BSDF')
    p.inputs['Coat Weight'].default_value=weight
    p.inputs['Coat Roughness'].default_value=rough
    return m

# The black Smart Pro, sampled from a seller's product photo of it (Data
# Frog's listing of the original Smart Pro, white, black and grey): a dark
# grey shell, 333333 on its flat face, the keys darker still with their
# letters raised in the same plastic, the sticks' caps dark grey, the
# sticks' light rings frosted white. The hexes here are darker than the
# photo's, as the Brick's are, so that under this studio the poster's face
# comes out at the photo's 333333. Plastic, so no metal: a satin finish
# under a clear coat, as the Brick's.
shell = coated(material('Black plastic shell', os.environ.get('SMARTPRO_SHELL','171717'), 0, .38))
plastic = coated(material('Black keys', '0e0e0e', 0, .32), .45)
engraved = material('Key markings', '262626', 0, .45)
black = material('Port and socket interiors', '0b0c10', 0, .75)
glass = material('Black glass', '07080b', .05, .12)
lightring = material('Frosted light ring', 'e8eaee', 0, .35)
rubber = material('Stick caps', '181818', 0, .7)

# The launcher's art's numbers (src/tourdevice.c, SP_*)
W, TOP, R = 188.0, 40.0, 27.0
FRONT, BACK = -8.5, 8.5

def outline(w,h,r,n=8):
    pts=[]
    for cx,cz,start in [(w/2-r,h/2-r,0),(-w/2+r,h/2-r,90),(-w/2+r,-h/2+r,180),(w/2-r,-h/2+r,270)]:
        for j in range(n+1):
            a=math.radians(start+j*90/n)
            pts.append((cx+r*math.cos(a),cz+r*math.sin(a)))
    return pts

def mesh(name, verts, faces, mat):
    me=bpy.data.meshes.new(name)
    me.from_pydata(verts,[],faces); me.update()
    ob=bpy.data.objects.new(name,me); scene.collection.objects.link(ob)
    if mat: me.materials.append(mat)
    objects.append(ob)
    return ob

def consistent(ob):
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode='OBJECT'); ob.select_set(False)

def normals(ob):
    bpy.context.view_layer.objects.active=ob
    ob.select_set(True)
    mod=ob.modifiers.new('Weighted corner normals','WEIGHTED_NORMAL')
    mod.keep_sharp=True; mod.weight=50
    bpy.ops.object.modifier_apply(modifier=mod.name)
    ob.select_set(False)

def profile(name,rings,mat,cx=0,cz=0,n=8):
    verts=[]
    for y,w,h,r in rings: verts.extend((x+cx,y,z+cz) for x,z in outline(w,h,r,n))
    k=len(verts)//len(rings)
    faces=[tuple(reversed(range(k))), tuple(range((len(rings)-1)*k,len(rings)*k))]
    for i in range(len(rings)-1):
        for j in range(k):
            a=i*k+j; b=i*k+(j+1)%k
            faces.append((a,b,b+k,a+k))
    ob=mesh(name,verts,faces,mat)
    consistent(ob)
    return ob

def rounded(name,w,h,depth,r,loc,mat,bevel=0,n=8):
    x,y,z=loc
    if bevel:
        b=min(bevel,depth/3,r/2)
        rings=[(-depth/2,w-2*b,h-2*b,max(.05,r-b)),(-depth/2+b,w,h,r),(depth/2-b,w,h,r),(depth/2,w-2*b,h-2*b,max(.05,r-b))]
    else: rings=[(-depth/2,w,h,r),(depth/2,w,h,r)]
    return profile(name,[(yy+y,ww,hh,rr) for yy,ww,hh,rr in rings],mat,x,z,n)

def cut(ob,cutter):
    bpy.context.view_layer.objects.active=ob
    mod=ob.modifiers.new('Cut','BOOLEAN'); mod.operation='DIFFERENCE'; mod.solver='EXACT'; mod.object=cutter
    bpy.ops.object.modifier_apply(modifier=mod.name)
    objects.remove(cutter); bpy.data.objects.remove(cutter,do_unlink=True)

def joined(name,parts):
    bpy.ops.object.select_all(action='DESELECT')
    for p in parts: p.select_set(True)
    bpy.context.view_layer.objects.active=parts[0]
    bpy.ops.object.join()
    for p in parts[1:]:
        if p in objects: objects.remove(p)
    parts[0].name=name
    parts[0].select_set(False)
    return parts[0]

def text(name,body,size,loc,mat,rot=(math.pi/2,0,0)):
    curve=bpy.data.curves.new(name,'FONT'); curve.body=body; curve.size=size
    curve.align_x='CENTER'; curve.align_y='CENTER'; curve.resolution_u=3
    ob=bpy.data.objects.new(name,curve); scene.collection.objects.link(ob)
    ob.location=loc; ob.rotation_euler=rot; curve.materials.append(mat)
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    bpy.ops.object.convert(target='MESH'); ob.select_set(False); objects.append(ob)
    return ob

def cylinder(name,r,depth,loc,mat,axis='Y',bevel=.12):
    bpy.ops.mesh.primitive_cylinder_add(vertices=48,radius=r,depth=depth,location=loc)
    ob=bpy.context.object; ob.name=name
    if axis=='Y': ob.rotation_euler[0]=math.pi/2
    elif axis=='X': ob.rotation_euler[1]=math.pi/2
    bpy.ops.object.transform_apply(location=False,rotation=True,scale=True)
    if mat: ob.data.materials.append(mat)
    objects.append(ob)
    if bevel:
        mod=ob.modifiers.new('Cap edge','BEVEL'); mod.width=bevel; mod.segments=3
        bpy.ops.object.modifier_apply(modifier=mod.name)
    for p in ob.data.polygons: p.use_smooth=len(p.vertices)==4
    ob.select_set(False)
    return ob

# One block, 188 x 80 and 17 deep, all four corners r 27, its edges softened
body=rounded('Plastic shell',W,2*TOP,BACK-FRONT,R,(0,0,0),shell,1.4,16)

# The glass, 122.1 x 69.1 about z 0.8, and the picture in it, 113.3 x 63.7
# (16:9). A separate named mesh, so site/pixel2.js can draw the launcher on it.
GZ=.8
cut(body,rounded('Glass recess cutter',122.2,69.2,1.0,2.6,(0,FRONT,GZ),None))
rounded('Black glass',122.1,69.1,.5,2.5,(0,FRONT+.3,GZ),glass,.08)
display=material('Display','080b08',0,.5)
p=display.node_tree.nodes.get('Principled BSDF')
p.inputs['Emission Color'].default_value=(.01,.01,.01,1)
p.inputs['Emission Strength'].default_value=1
sw,sh=113.3,63.7; sy=FRONT+.04
screen=mesh('Screen',[(-sw/2,sy,GZ-sh/2),(sw/2,sy,GZ-sh/2),(sw/2,sy,GZ+sh/2),(-sw/2,sy,GZ+sh/2)],[(0,1,2,3)],display)
uv=screen.data.uv_layers.new(name='UVMap')
for i,co in enumerate([(0,0),(1,0),(1,1),(0,1)]): uv.data[i].uv=co

# The d-pad: (-76.7, 13.65), its half span 9.6, the arms 7.0 wide
def crossmesh(name,cx,cz,half,arm,front,rear,mat,bevel=.35):
    pts=[(-arm,half),(arm,half),(arm,arm),(half,arm),(half,-arm),(arm,-arm),(arm,-half),(-arm,-half),(-arm,-arm),(-half,-arm),(-half,arm),(-arm,arm)]
    verts=[(cx+x,y,cz+z) for y in [front,rear] for x,z in pts]
    n=len(pts); faces=[tuple(range(n)),tuple(reversed(range(n,2*n)))]
    for i in range(n): faces.append((i,(i+1)%n,(i+1)%n+n,i+n))
    ob=mesh(name,verts,faces,mat)
    consistent(ob)
    if bevel:
        bpy.context.view_layer.objects.active=ob; ob.select_set(True)
        mod=ob.modifiers.new('Rounded cross','BEVEL'); mod.width=bevel; mod.segments=3
        bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False)
    return ob
dx,dz=-76.7,13.65
cut(body,crossmesh('D-pad socket cutter',dx,dz,9.6+.45,3.5+.45,FRONT-1,FRONT+1.6,None))
crossmesh('D-pad socket',dx,dz,9.6+.43,3.5+.43,FRONT+1.2,FRONT+1.5,black,.2)
crossmesh('D-pad',dx,dz,9.6,3.5,FRONT-1.3,FRONT+1.3,plastic,.6)
for i in range(4):
    a=i*math.pi/2; pts=[(-1.2,5.9),(1.2,5.9),(0,7.6)]
    verts=[(dx+x*math.cos(a)-z*math.sin(a),FRONT-1.32,dz+x*math.sin(a)+z*math.cos(a)) for x,z in pts]
    mesh('D-pad arrow %d'%i,verts,[(0,1,2)],engraved)

# A B X Y: the diamond about (75.8, 13.6), each key 7.4 from it, 7.5 across,
# A on the right as printed
for label,x,z in [('A',83.2,13.6),('B',75.8,6.2),('X',75.8,21.0),('Y',68.4,13.6)]:
    cut(body,cylinder(label+' bore',3.75+.45,3,(x,FRONT,z),None,bevel=0))
    cylinder(label+' socket',3.75+.43,.3,(x,FRONT+1.4,z),black,bevel=.1)
    cylinder(label+' key',3.75,2.6,(x,FRONT-.05,z),plastic,bevel=.45)
    text(label+' marking',label,3.0,(x,FRONT-1.36,z),engraved)

# MENU, SELECT and START: round keys 6.6 across under the sticks
for name,x,z in [('MENU',-67.6,-28.1),('SELECT',66.9,-28.2),('START',76.5,-28.2)]:
    cut(body,cylinder(name+' bore',3.3+.4,3,(x,FRONT,z),None,bevel=0))
    cylinder(name+' socket',3.3+.38,.3,(x,FRONT+1.4,z),black,bevel=.1)
    cylinder(name+' key',3.3,2.2,(x,FRONT+.15,z),plastic,bevel=.35)

# The sticks at (-73.0, -12.2) and (72.9, -12.2), Switch-style as TrimUI's
# six-view shows them: a frosted light ring 19.2 across, a low collar
# filling the well in it, and on its shaft a cap 11.6 across with a raised
# rim and a dished top, its rim 2.5 out of the face
def switch_stick(name,x,z,well_r,cap_r,out,cap_mat,collar_mat):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48,ring_count=24,radius=1,location=(x,FRONT+.2,z))
    collar=bpy.context.object; collar.name=name+' stick collar'
    collar.scale=(well_r,out*.4,well_r)
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    for poly in collar.data.polygons: poly.use_smooth=True
    collar.data.materials.append(collar_mat); objects.append(collar); collar.select_set(False)
    cylinder(name+' stick shaft',cap_r*.4,out,(x,FRONT-out/2,z),black,bevel=0)
    cap=cylinder(name+' stick cap',cap_r,1.4,(x,FRONT-out+.7,z),cap_mat,bevel=.45)
    # The dish: a sphere's cap 0.5 deep, 9 across
    dish_r,deep=cap_r-1.3,.5
    big=dish_r**2/(2*deep)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=64,ring_count=32,radius=big,location=(x,FRONT-out-big+deep,z))
    cutter=bpy.context.object; objects.append(cutter); cutter.select_set(False)
    cut(cap,cutter)
    bpy.ops.mesh.primitive_torus_add(major_radius=cap_r-.5,minor_radius=.45,major_segments=64,minor_segments=12,
                                     location=(x,FRONT-out,z),rotation=(math.pi/2,0,0))
    rim=bpy.context.object; rim.name=name+' cap rim'
    for poly in rim.data.polygons: poly.use_smooth=True
    rim.data.materials.append(cap_mat); objects.append(rim); rim.select_set(False)
for name,x in [('Left',-73.0),('Right',72.9)]:
    z=-12.2
    cut(body,cylinder(name+' stick well cutter',9.6+.1,4,(x,FRONT,z),None,bevel=0))
    ring=cylinder(name+' light ring',9.6,.8,(x,FRONT+.35,z),lightring,bevel=.15)
    cut(ring,cylinder(name+' ring hole',7.2,2,(x,FRONT,z),None,bevel=0))
    cylinder(name+' stick well',7.2,.3,(x,FRONT+1.6,z),black,bevel=.1)
    switch_stick(name,x,z,7.0,5.8,2.5,rubber,shell)

# The speaker grilles: two rows of six holes, 7.2 wide, about (-56.2, -35.8)
# and (56.4, -35.8); the light between them, a small frosted dot
for gx in [-56.2,56.4]:
    holes=[]
    for dzr in (.6,-.6):
        for i in range(6):
            holes.append(cylinder('Grille hole',.35,3,(gx-3.6+7.2*i/5,FRONT,-35.8+dzr),None,bevel=0))
    cut(body,joined('Grille cutter',holes))
    rounded('Grille floor',8.0,2.4,.1,.4,(gx,FRONT+1.2,-35.8),black)
cut(body,cylinder('Light cutter',.8,2,(0,FRONT,-35.8),None,bevel=0))
cylinder('Light',.8,.6,(0,FRONT+.4,-35.8),lightring,bevel=.1)

# The top edge's keys, as bands across its depth that follow the ends'
# curve: L and R toward the front, L2 and R2 behind them, POWER and the
# volume keys in the middle. Each stands out of the edge to its top. The
# shoulders as TrimUI's six-view product image shows them (measured on it at
# 5.54 px a millimetre): L and R from x 66 down the corner to z 27, 1.0
# proud; L2 and R2 no taller, but triggers that reach 2.8 behind the back
# and hang 4.5 down it.
def top_point(s):
    """The top half of the outline by its length from the left end (x -94,
    z 13): a point and its outward normal"""
    arc=R*math.pi/2; flat=W-2*R
    if s<arc:
        a=math.pi-s/R; return (-W/2+R+R*math.cos(a),TOP-R+R*math.sin(a)),(math.cos(a),math.sin(a))
    if s<arc+flat: return (-W/2+R+(s-arc),TOP),(0,1)
    a=math.pi/2-(s-arc-flat)/R
    return (W/2-R+R*math.cos(a),TOP-R+R*math.sin(a)),(math.cos(a),math.sin(a))
LENGTH=2*R*math.pi/2+W-2*R
def top_key(name,x0,x1,y0,y1,height,mat,inner=.6):
    samples=[top_point(i*LENGTH/2000) for i in range(2001)]
    path=[(p,n) for p,n in samples if x0<=p[0]<=x1 and p[1]>=TOP-R]
    rows=[]
    for (px,pz),(nx,nz) in path:
        low=(px-nx*inner,pz-nz*inner); outer=(px+nx*height,pz+nz*height)
        rows.append([(low[0],y0,low[1]),(outer[0],y0,outer[1]),(outer[0],y1,outer[1]),(low[0],y1,low[1])])
    verts=[v for row in rows for v in row]
    faces=[(0,1,2,3),tuple(reversed(range(len(verts)-4,len(verts))))]
    for i in range(len(rows)-1):
        for j in range(4):
            a=i*4+j; b=i*4+(j+1)%4
            faces.append((a,b,b+4,a+4))
    ob=mesh(name,verts,faces,mat)
    consistent(ob)
    bpy.context.view_layer.objects.active=ob; ob.select_set(True)
    mod=ob.modifiers.new('Rounded key','BEVEL'); mod.width=min(.4,height/3); mod.segments=3
    mod.limit_method='ANGLE'; mod.angle_limit=math.radians(30)
    bpy.ops.object.modifier_apply(modifier=mod.name); ob.select_set(False)
    return ob
def span(side,inner,outer):
    return (-outer,-inner) if side<0 else (inner,outer)
for side in (-1,1):
    top_key(('L1','R1')[side>0],*span(side,66.0,90.0),-5.0,.6,1.0,plastic)
    top_key(('L2','R2')[side>0],*span(side,66.0,88.0),2.2,BACK,1.0,plastic)
    top_key(('L2','R2')[side>0]+' trigger',*span(side,66.0,88.0),BACK-.2,BACK+2.8,1.0,plastic,inner=4.5)
top_key('POWER',-35.4-5.0,-35.4+5.0,-3.8,1.0,.8,plastic)
top_key('VOL-',25.2-5.6,25.2+5.6,-3.8,1.0,.8,plastic)
top_key('VOL+',36.5-5.6,36.5+5.6,-3.8,1.0,.8,plastic)
# The USB-C port in the middle of the top edge, 8.8 x 2.6
def toppiece(name,w,h,depth,r,x,y,mat,z=TOP):
    ob=rounded(name,w,h,depth,r,(0,0,0),mat,min(.08,depth/3))
    ob.rotation_euler=(math.pi/2,0,0); ob.location=(x,y,z)
    return ob
cut(body,toppiece('USB-C cutter',8.8,2.6,3,1.3,0,-1.4,None))
toppiece('USB-C interior',8.75,2.55,.1,1.25,0,-1.4,black,z=TOP-1.2)
toppiece('USB-C tongue',6.4,.7,.2,.2,0,-1.4,plastic,z=TOP-.5)

for ob in objects:
    if ob.type=='MESH': normals(ob)

root=bpy.data.objects.new('TrimUI Smart Pro',None); scene.collection.objects.link(root)
for ob in objects: ob.parent=root
# The Pixel 2's studio, unchanged, so the posters match
scene.render.engine='CYCLES'; scene.cycles.samples=32
scene.cycles.use_denoising=True
scene.render.image_settings.file_format='PNG'
scene.render.film_transparent=False
scene.world.use_nodes=True
world_nodes=scene.world.node_tree.nodes; world_nodes.clear()
studio_image=world_nodes.new('ShaderNodeTexEnvironment')
studio_image.image=bpy.data.images.load(str(Path(bpy.utils.system_resource('DATAFILES'))/'studiolights/world/studio.exr'))
background=world_nodes.new('ShaderNodeBackground'); background.inputs[1].default_value=STUDIO
world_out=world_nodes.new('ShaderNodeOutputWorld')
scene.world.node_tree.links.new(studio_image.outputs['Color'],background.inputs['Color'])
scene.world.node_tree.links.new(background.outputs[0],world_out.inputs['Surface'])
scene.view_settings.view_transform='AgX'
scene.view_settings.look='AgX - Medium High Contrast'

def area(name,loc,power,size,scale=1):
    data=bpy.data.lights.new(name,'AREA'); data.energy=power; data.shape='RECTANGLE'; data.size=size; data.size_y=size*scale
    ob=bpy.data.objects.new(name,data); scene.collection.objects.link(ob); ob.location=loc
    ob.rotation_euler=(Vector((0,0,0))-ob.location).to_track_quat('-Z','Y').to_euler()
    return ob
area('Large softbox',(-80,-100,110),220000,90,1.5)
area('Right strip',(85,-35,35),160000,20,5)
area('Rear rim',(30,70,90),240000,65,1.5)
area('Front fill',(0,-110,-40),55000,70)
area('Front softbox',(0,-300,25),float(os.environ.get('FRONT','400000')),700,.45)
camdata=bpy.data.cameras.new('Review camera'); camera=bpy.data.objects.new('Review camera',camdata); scene.collection.objects.link(camera); scene.camera=camera
camdata.type='ORTHO'; camdata.ortho_scale=200
camera.location=(0,-260,0); camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'smartpro.blend'))
bpy.ops.object.select_all(action='DESELECT')
for ob in objects:
    if ob != screen: ob.select_set(True)
bpy.context.view_layer.objects.active=body
bpy.ops.object.join()
body.name='Housing and controls'
bpy.ops.object.select_all(action='DESELECT')
root.select_set(True); body.select_set(True); screen.select_set(True)
root.scale=(.001,)*3
(ROOT/'site/models').mkdir(parents=True,exist_ok=True)
bpy.ops.export_scene.gltf(filepath=str(ROOT/'site/models/smartpro.glb'),export_format='GLB',use_selection=True,export_apply=True,export_yup=True,export_cameras=False,export_lights=False)
root.scale=(1,1,1)
if '--render' in sys.argv:
    inspection=area('Inspection fill',(0,-100,0),65000,90)
    for name,loc in [('front',(0,-260,0)),('back',(0,260,0)),('left',(-260,0,0)),('right',(260,0,0)),('top',(0,0,260)),('bottom',(0,0,-260))]:
        camera.location=loc
        inspection.location=Vector(loc).normalized()*110
        inspection.rotation_euler=(-inspection.location).to_track_quat('-Z','Y').to_euler()
        camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
        if name in ('left','right'):
            scene.render.resolution_x=300; scene.render.resolution_y=900; camdata.ortho_scale=102
        elif name in ('top','bottom'):
            scene.render.resolution_x=1800; scene.render.resolution_y=300; camdata.ortho_scale=204
            camera.rotation_euler=(0,0,0) if name=='top' else (math.pi,0,0)
        else:
            scene.render.resolution_x=1800; scene.render.resolution_y=900; camdata.ortho_scale=204
        scene.render.filepath=str(OUT/(name+'.png'))
        bpy.ops.render.render(write_still=True)
    inspection.hide_render=True
    # The Pixel 2 poster's pose and scale: 109 mm over its 960 px is 8.807
    # px a millimetre, so 1720 px is 195.3 mm across and 880 px 99.9 high
    root.rotation_euler=(Matrix.Rotation(-.28,4,'Z')).to_euler()
    camera.location=(0,-260,0)
    camera.rotation_euler=(Vector((0,0,0))-camera.location).to_track_quat('-Z','Y').to_euler()
    camdata.ortho_scale=1720*109/960
    scene.render.resolution_x=1720; scene.render.resolution_y=880
    scene.render.film_transparent=True
    nodes=display.node_tree.nodes; nodes.clear()
    picture=os.environ.get('SMARTPRO_SCREEN', str(ROOT/'res/readme/smartpro/systems.png'))
    image=nodes.new('ShaderNodeTexImage'); image.image=bpy.data.images.load(picture)
    emission=nodes.new('ShaderNodeEmission'); output=nodes.new('ShaderNodeOutputMaterial')
    display.node_tree.links.new(image.outputs['Color'],emission.inputs['Color'])
    display.node_tree.links.new(emission.outputs[0],output.inputs['Surface'])
    scene.render.filepath=str(OUT/'hero.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'site/models/smartpro-poster.png'))
    thumb=bpy.data.images.load(str(ROOT/'site/models/smartpro-poster.png'))
    thumb.scale(thumb.size[0]//4,thumb.size[1]//4)
    thumb.filepath_raw=str(ROOT/'site/models/smartpro-thumb.png'); thumb.file_format='PNG'; thumb.save()
    # The music section's picture, as the Pixel 2's: the same pose and
    # scale, its own Now Playing (res/readme/smartpro/nowplaying.png) on the screen
    image.image=bpy.data.images.load(str(ROOT/'res/readme/smartpro/nowplaying.png'))
    scene.render.filepath=str(OUT/'music.png')
    bpy.ops.render.render(write_still=True)
    bpy.data.images['Render Result'].save_render(str(ROOT/'site/models/smartpro-music.png'))
print('Smart Pro asset:',ROOT/'site/models/smartpro.glb')
