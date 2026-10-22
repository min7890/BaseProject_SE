"""Blender-only asset authoring. Run with blender --background --python this_file.
All generated files stay inside this resource pack. No game integration.
"""
import bpy, math, json, os, random
from mathutils import Vector, Matrix
from pathlib import Path

BASE = Path(__file__).resolve().parents[1]
random.seed(37)
bpy.ops.object.select_all(action='SELECT')
bpy.ops.object.delete(use_global=False)
for c in list(bpy.data.collections):
    if c.name != 'Collection': bpy.data.collections.remove(c)
SC = bpy.context.scene
SC.unit_settings.system = 'METRIC'
SC.render.fps = 30
SC.world.color = (.18,.18,.18)
M = {}
palette = {
 'skin':(.48,.30,.20), 'skin_warm':(.65,.43,.29), 'skin_deep':(.24,.13,.09),
 'linen':(.49,.45,.33), 'indigo':(.105,.18,.23), 'moss':(.23,.29,.16),
 'oxblood':(.32,.105,.075), 'leather':(.16,.075,.035), 'iron':(.19,.23,.25),
 'hair':(.055,.033,.022), 'eye':(.018,.025,.025), 'bone':(.68,.62,.43),
 'wood':(.25,.14,.065), 'wood_light':(.39,.25,.12), 'plaster':(.49,.46,.36),
 'stone':(.30,.34,.34), 'slate':(.13,.19,.22), 'glass':(.12,.24,.24),
 'amber':(.95,.37,.065), 'wolf':(.29,.33,.33), 'wolf_light':(.47,.47,.40),
 'tiger':(.59,.28,.085), 'stripe':(.065,.046,.031), 'deer':(.36,.21,.105),
 'leaf':(.17,.25,.15), 'leaf_light':(.28,.34,.18), 'grass':(.28,.31,.16),
 'earth':(.22,.17,.105), 'crystal':(.065,.06,.12), 'water':(.075,.18,.21)
}
for n,col in palette.items():
    mat=bpy.data.materials.new(n); mat.diffuse_color=(*col,1); mat.use_nodes=True
    bs=mat.node_tree.nodes.get('Principled BSDF'); bs.inputs['Base Color'].default_value=(*col,1)
    bs.inputs['Roughness'].default_value=.86
    if n=='iron': bs.inputs['Metallic'].default_value=.65; bs.inputs['Roughness'].default_value=.4
    if n=='amber': bs.inputs['Emission Color'].default_value=(*col,1); bs.inputs['Emission Strength'].default_value=2
    M[n]=mat

def collection(name):
    c=bpy.data.collections.new(name); SC.collection.children.link(c); return c
def move_collection(o,c):
    for old in list(o.users_collection): old.objects.unlink(o)
    c.objects.link(o)
def finish(o,name,mat,c):
    o.name=name; o.data.materials.append(M[mat]); move_collection(o,c)
    if o.type=='MESH':
        for p in o.data.polygons: p.use_smooth=False
        # Every part carries an editable UV map, even for solid palette materials.
        if not o.data.uv_layers:
            uv=o.data.uv_layers.new(name='UVMap')
            for p in o.data.polygons:
                normal=p.normal; axes=sorted(range(3),key=lambda i:abs(normal[i]))[:2]
                for li in p.loop_indices:
                    v=o.data.vertices[o.data.loops[li].vertex_index].co
                    uv.data[li].uv=(v[axes[0]],v[axes[1]])
    o.asset_mark(); return o
def cube(name,loc,size,mat,c,bevel=0):
    bpy.ops.mesh.primitive_cube_add(size=1,location=loc); o=bpy.context.object
    o.scale=size; bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    if bevel:
        mod=o.modifiers.new('Worn edges','BEVEL');mod.width=bevel;mod.segments=1
        bpy.ops.object.modifier_apply(modifier=mod.name)
    return finish(o,name,mat,c)
def ico(name,loc,size,mat,c,sub=1):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=sub,radius=1,location=loc)
    o=bpy.context.object;o.scale=size;bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    return finish(o,name,mat,c)
def beam(name,a,b,width,mat,c,width2=None):
    a,b=Vector(a),Vector(b);o=cube(name,(a+b)/2,(width,width if width2 is None else width2,(b-a).length),mat,c)
    o.rotation_mode='QUATERNION';o.rotation_quaternion=(b-a).to_track_quat('Z','Y');return o
def mesh(name,verts,faces,mat,c):
    d=bpy.data.meshes.new(name);d.from_pydata(verts,[],faces);d.update()
    o=bpy.data.objects.new(name,d);c.objects.link(o);return finish(o,name,mat,c)
def loft(name,points,radii,mat,c,sides=8,axis='Z'):
    vv=[];ff=[]
    for i,p in enumerate(points):
        if axis=='Y': u,v=Vector((1,0,0)),Vector((0,0,1))
        else:
            tangent=Vector(points[min(i+1,len(points)-1)])-Vector(points[max(0,i-1)])
            if tangent.length<.001: tangent=Vector((0,0,1))
            tangent.normalize();u=tangent.cross(Vector((0,1,0)))
            if u.length<.01:u=tangent.cross(Vector((1,0,0)))
            u.normalize();v=tangent.cross(u).normalized()
        rx,ry=radii[i]
        for j in range(sides):
            t=2*math.pi*j/sides;vv.append(Vector(p)+u*rx*math.cos(t)+v*ry*math.sin(t))
        if i:
            for j in range(sides):ff.append(((i-1)*sides+j,(i-1)*sides+(j+1)%sides,i*sides+(j+1)%sides,i*sides+j))
    ff.extend([tuple(reversed(range(sides))),tuple((len(points)-1)*sides+j for j in range(sides))])
    return mesh(name,vv,ff,mat,c)
def bind(o,rig,weights):
    o.parent=rig
    for bn,entries in weights.items():
        g=o.vertex_groups.new(name=bn)
        for idx,w in entries:
            if w>1e-5:g.add([idx],w,'REPLACE')
    mod=o.modifiers.new('Skin','ARMATURE');mod.object=rig
def rigid(o,rig,bn):bind(o,rig,{bn:[(i,1) for i in range(len(o.data.vertices))]})
def chain_skin(o,rig,bones,points):
    # Inverse-distance to joints blends adjacent bones over a finite seam width.
    pts=list(map(Vector,points));weights={b:[] for b in bones}
    for vert in o.data.vertices:
        p=o.matrix_world@vert.co; best=None
        for i in range(len(bones)):
            a,b=pts[i],pts[i+1];d=b-a;t=max(0,min(1,(p-a).dot(d)/d.length_squared))
            dist=(p-(a+t*d)).length
            if best is None or dist<best[0]:best=(dist,i,t)
        _,i,t=best
        w={bones[i]:1.0}
        if t<.22 and i>0:w={bones[i]:.5+t/.44,bones[i-1]:.5-t/.44}
        elif t>.78 and i<len(bones)-1:w={bones[i]:.5+(1-t)/.44,bones[i+1]:.5-(1-t)/.44}
        for bn,x in w.items():weights[bn].append((vert.index,x))
    bind(o,rig,weights)
def armature(name,defs,c):
    bpy.ops.object.armature_add();r=bpy.context.object;r.name=name;move_collection(r,c)
    bpy.ops.object.mode_set(mode='EDIT');r.data.edit_bones.remove(r.data.edit_bones[0])
    for bn,a,b,par in defs:
        q=r.data.edit_bones.new(bn);q.head=a;q.tail=b
        if par:q.parent=r.data.edit_bones[par]
    bpy.ops.object.mode_set(mode='OBJECT');r.show_in_front=True;r.data.display_type='OCTAHEDRAL'
    r['forward']='-Y';r['up']='+Z';r['units']='metres';r['animation_fps']=30
    return r
def pose_endpoints(r,bn,a,b):
    pb=r.pose.bones[bn];rest=r.data.bones[bn]
    a,b=Vector(a),Vector(b);delta=(rest.tail_local-rest.head_local).normalized().rotation_difference((b-a).normalized())
    rot=delta.to_matrix().to_4x4()@rest.matrix_local.to_quaternion().to_matrix().to_4x4()
    rot.translation=a;pb.matrix=rot
    bpy.context.view_layer.update()
def ik2(a,b,length1,length2,bend):
    a,b=Vector(a),Vector(b);d=b-a;dist=min(d.length,length1+length2-.0001);axis=d.normalized()
    along=(length1**2-length2**2+dist**2)/(2*dist)
    h=math.sqrt(max(0,length1**2-along**2));v=Vector(bend);v=(v-axis*v.dot(axis)).normalized()
    return a+axis*along+v*h

manifest={'pack':'Greyhaven Starter','version':'0.1','authoring':'Blender 5.2','fps':30,'units':'metres','forward':'-Y','rigs':{},'static':[]}
rigs=[];variants=[]

# HUMAN: head height .26 m, crown 1.82 m = seven head units.
hc=collection('HUMAN | modular seven-head adult')
defs=[('root',(0,0,0),(0,0,.18),None),('pelvis',(0,0,.94),(0,0,1.06),'root'),
      ('spine',(0,0,1.06),(0,0,1.29),'pelvis'),('chest',(0,0,1.29),(0,0,1.48),'spine'),
      ('neck',(0,0,1.48),(0,0,1.58),'chest'),('head',(0,0,1.58),(0,0,1.82),'neck')]
human_chains={}
for s,x in [('L',1),('R',-1)]:
    leg=[(x*.105,0,.98),(x*.105,-.035,.55),(x*.105,0,.12),(x*.105,-.18,.055)]
    arm=[(x*.20,0,1.45),(x*.355,0,1.16),(x*.46,-.015,.92),(x*.50,-.025,.81)]
    for names,pts,parent in [(['thigh','shin','foot'],leg,'pelvis'),(['upperarm','forearm','hand'],arm,'chest')]:
        bns=[n+'.'+s for n in names];human_chains[(names[0],s)]=(bns,pts)
        for i,bn in enumerate(bns):defs.append((bn,pts[i],pts[i+1],parent if i==0 else bns[i-1]))
human=armature('RIG_Human_7H',defs,hc)
human['height_m']=1.82;human['head_units']=7
for name,z,rx,ry,bn in [('Body_pelvis',1.0,.165,.105,'pelvis'),('Body_chest',1.32,.205,.105,'chest')]:
    o=ico(name,(0,0,z),(rx,ry,.17),'skin',hc,2);rigid(o,human,bn);o.hide_render=True;o.hide_set(True);o['covered_by']='Outfit torso / trousers'
neck=loft('Body_neck',[(0,0,1.46),(0,0,1.60)],[(.055,.055),(.06,.06)],'skin',hc);rigid(neck,human,'neck')
head=loft('Head_01_angular',[(0,0,1.56),(0,-.012,1.60),(0,0,1.70),(0,.01,1.78),(0,.015,1.82)],[(.045,.058),(.075,.075),(.095,.086),(.087,.075),(.048,.05)],'skin',hc,10);rigid(head,human,'head')
for s,x in [('L',1),('R',-1)]:
    ear=ico('Ear.'+s,(x*.094,.005,1.69),(.022,.025,.038),'skin',hc);rigid(ear,human,'head')
    eye=ico('Face_eye.'+s,(x*.037,-.077,1.704),(.013,.009,.010),'eye',hc);rigid(eye,human,'head')
    brow=beam('Face_brow.'+s,(x*.020,-.083,1.724),(x*.060,-.078,1.728),.012,'hair',hc);rigid(brow,human,'head')
nose=ico('Face_nose',(0,-.090,1.674),(.018,.027,.026),'skin',hc);rigid(nose,human,'head')
mouth=beam('Face_mouth',(-.025,-.079,1.625),(.025,-.079,1.625),.006,'leather',hc);rigid(mouth,human,'head')
hair=loft('Hair_01_cropped',[(0,.014,1.73),(0,.014,1.79),(0,.014,1.831)],[(.099,.086),(.092,.082),(.035,.035)],'hair',hc,10);rigid(hair,human,'head')
hair2=ico('Hair_02_tied_back',(0,.08,1.73),(.09,.065,.085),'hair',hc,2);rigid(hair2,human,'head');hair2.hide_render=True;hair2.hide_set(True);variants.append(hair2)
for s,x in [('L',1),('R',-1)]:
    bns,p=human_chains[('thigh',s)]
    leg=loft('Trousers.'+s,[p[0],(x*.105,-.012,.78),p[1],(x*.105,-.015,.34),p[2]],[(.09,.092),(.078,.075),(.062,.059),(.06,.057),(.048,.046)],'leather',hc)
    chain_skin(leg,human,bns,p)
    boot=loft('Boot.'+s,[(x*.105,0,.30),(x*.105,0,.14)],[(.066,.061),(.059,.06)],'leather',hc);rigid(boot,human,'shin.'+s)
    foot=cube('Boot_foot.'+s,(x*.105,-.055,.065),(.125,.255,.13),'leather',hc,.018);rigid(foot,human,'foot.'+s)
    bns,p=human_chains[('upperarm',s)]
    sleeve=loft('Sleeve.'+s,[p[0],(x*.29,0,1.28),p[1],(x*.41,-.008,1.04),p[2]],[(.087,.083),(.077,.074),(.063,.06),(.057,.055),(.05,.047)],'indigo',hc)
    chain_skin(sleeve,human,bns,p)
    hand=ico('Hand.'+s,(x*.48,-.02,.868),(.046,.035,.07),'skin',hc,2);rigid(hand,human,'hand.'+s)
    thumb=ico('Thumb.'+s,(x*.445,-.040,.876),(.022,.024,.035),'skin',hc);rigid(thumb,human,'hand.'+s)
torso=loft('Tunic_01_indigo',[(0,0,.88),(0,0,1.00),(0,0,1.12),(0,0,1.31),(0,0,1.43),(0,0,1.48)],[(.205,.13),(.174,.115),(.16,.108),(.215,.122),(.22,.115),(.125,.09)],'indigo',hc,10)
chain_skin(torso,human,['pelvis','spine','chest'],[(0,0,.94),(0,0,1.06),(0,0,1.29),(0,0,1.48)])
belt=loft('Belt',[(0,0,1.07),(0,0,1.115)],[(.18,.121),(.178,.12)],'leather',hc,10);rigid(belt,human,'spine')
buckle=cube('Belt_buckle',(0,-.123,1.09),(.05,.018,.044),'iron',hc,.005);rigid(buckle,human,'spine')
collar=loft('Linen_collar',[(0,0,1.43),(0,0,1.49)],[(.103,.078),(.073,.065)],'linen',hc,8);rigid(collar,human,'chest')
for name,material in [('Tunic_02_moss','moss'),('Tunic_03_oxblood','oxblood')]:
    o=torso.copy();o.data=torso.data.copy();hc.objects.link(o);o.name=name;o.data.materials.clear();o.data.materials.append(M[material]);o.hide_render=True;o.hide_set(True);o['swap_slot']='torso';variants.append(o)
apron=loft('Accessory_apron',[(0,-.092,.80),(0,-.097,1.06)],[(.135,.035),(.135,.035)],'linen',hc,6);rigid(apron,human,'pelvis');apron.hide_render=True;apron.hide_set(True);variants.append(apron)
for obj in hc.objects:
    if obj.type=='MESH':obj['assembly']='Use same origin, same armature and unmodified rest pose';obj['swap_slot']=obj.get('swap_slot',obj.name.split('_')[0])

def human_frame(clip,t):
    walk=clip=='Walk';run=clip=='Run';moving=walk or run
    theta=2*math.pi*t;bob=(-.035 if walk else -.085)+(.012 if walk else .025)*(1-math.cos(2*theta)) if moving else 0
    jump=(.48*math.sin(math.pi*max(0,min(1,(t-.18)/.64)))) if clip=='Jump' and .18<t<.82 else 0
    z=bob+jump
    yaw=math.radians(90)*(t*t*(3-2*t))*(1 if clip=='TurnLeft' else -1) if clip in ['TurnLeft','TurnRight'] else 0
    rot=Matrix.Rotation(yaw,4,'Z')
    def tr(p):return rot@Vector(p)+Vector((0,0,z))
    for bn,a,b,par in defs[:6]:
        if bn=='root':human.pose.bones[bn].matrix=rot@human.data.bones[bn].matrix_local;bpy.context.view_layer.update()
        else:pose_endpoints(human,bn,tr(a),tr(b))
    for s,x in [('L',1),('R',-1)]:
        phase=theta+(0 if s=='L' else math.pi)
        for key in ['thigh','upperarm']:
            bns,pts=human_chains[(key,s)];p=list(map(Vector,pts))
            if key=='thigh':
                hip=p[0]+Vector((0,0,z));foot=p[2].copy()
                if moving:
                    foot.y+=(.16 if walk else .29)*math.cos(phase)
                    foot.z+=(.085 if walk else .16)*max(0,math.sin(phase))
                if clip=='Jump':foot.z+=jump;foot.y+=.06*math.sin(math.pi*t)
                knee=ik2(hip,foot,(p[1]-p[0]).length,(p[2]-p[1]).length,(0,-1,0))
                targets=[hip,knee,foot,foot+(p[3]-p[2])]
                for i,bn in enumerate(bns):pose_endpoints(human,bn,rot@targets[i],rot@targets[i+1])
            else:
                shoulder=p[0]+Vector((0,0,z));elbow=p[1]+Vector((0,0,z));wrist=p[2]+Vector((0,0,z))
                swing=(.12 if walk else .24)*math.cos(phase) if moving else .008*math.sin(theta)
                elbow.y-=swing*.6;wrist.y-=swing
                if clip=='Attack' and s=='R':
                    hit=math.sin(math.pi*t)
                    elbow=Vector((-.31,-.18,1.27+z));wrist=Vector((-.23+.42*math.sin(2*math.pi*t),-.18-.40*hit,1.12+.48*hit+z))
                    elbow=ik2(shoulder,wrist,(p[1]-p[0]).length,(p[2]-p[1]).length,(-1,0,1))
                if clip=='Jump':elbow.y-=.11*math.sin(math.pi*t);wrist.z+=.16*math.sin(math.pi*t)
                # Constrain wrist to the two-bone reach, then solve elbow to preserve lengths.
                reach=(p[1]-p[0]).length+(p[2]-p[1]).length-.001
                if (wrist-shoulder).length>reach:wrist=shoulder+(wrist-shoulder).normalized()*reach
                elbow=ik2(shoulder,wrist,(p[1]-p[0]).length,(p[2]-p[1]).length,(x, -.25, -.1))
                targets=[shoulder,elbow,wrist,wrist+(p[3]-p[2])]
                for i,bn in enumerate(bns):pose_endpoints(human,bn,rot@targets[i],rot@targets[i+1])

def actions_for(r,frame_fn,prefix):
    durations={'BindPose':1,'Idle':61,'TurnBase':1,'Walk':33,'Run':23,'TurnLeft':25,'TurnRight':25,'Attack':25,'Jump':37}
    clips=[]
    for name,end in durations.items():
        r.animation_data_create();r.animation_data.action=None
        act=bpy.data.actions.new(prefix+'|'+name);r.animation_data.action=act
        act.use_fake_user=True
        for f in range(1,end+1):
            r.animation_data.action=None
            SC.frame_set(f)
            for pb in r.pose.bones:pb.matrix_basis=Matrix.Identity(4);pb.rotation_mode='QUATERNION'
            bpy.context.view_layer.update()
            if name!='BindPose':frame_fn(name,(f-1)/max(1,end-1))
            r.animation_data.action=act
            for pb in r.pose.bones:
                pb.keyframe_insert('location',frame=f,group=pb.name)
                pb.keyframe_insert('rotation_quaternion',frame=f,group=pb.name)
                pb.keyframe_insert('scale',frame=f,group=pb.name)
        r.animation_data.action=None
        track=r.animation_data.nla_tracks.new();track.name=name
        strip=track.strips.new(name,1,act);track.mute=True
        loop=name in ['Idle','Walk','Run']
        if name=='Attack':
            act.pose_markers.new('impact').frame=round(end*.52)
        if name=='Jump':
            for label,f in [('takeoff',8),('apex',19),('land',31)]:act.pose_markers.new(label).frame=f
        clips.append({'name':name,'action':act.name,'frames':[1,end],'seconds':(end-1)/30,'loop':loop,'root_motion': 'yaw_90deg' if name.startswith('Turn') and name!='TurnBase' else 'in_place'})
    for pb in r.pose.bones:pb.matrix_basis=Matrix.Identity(4)
    manifest['rigs'][r.name]={'collection':r.users_collection[0].name,'bones':len(r.data.bones),'clips':clips}
    rigs.append(r)
actions_for(human,human_frame,'Human')

# QUADRUPEDS. True knee -> hock -> metatarsal silhouette, with separate foot bones.
animal_specs={
 'Wolf':dict(mat='wolf',L=.95,W=.25,H=.80,neck=.30,head=.25,tail=.52,behavior='neutral_defensive',gait='diagonal trot / suspended gallop'),
 'Tiger':dict(mat='tiger',L=1.35,W=.36,H=.86,neck=.27,head=.30,tail=.85,behavior='dangerous_predator',gait='diagonal walk / transverse gallop'),
 'Deer':dict(mat='deer',L=1.05,W=.24,H=1.04,neck=.50,head=.22,tail=.16,behavior='gentle_herbivore',gait='diagonal walk / bound')}
for species,S in animal_specs.items():
    c=collection(species.upper()+' | modular quadruped');L,W,H=S['L'],S['W'],S['H']
    front=-L*.37;back=L*.38;necktop=(0,front-.18,H+S['neck']);headtip=(0,front-.18-S['head'],H+S['neck']-.055)
    ad=[('root',(0,0,0),(0,0,.15),None),('pelvis',(0,back,H),(0,0,H),'root'),('spine',(0,0,H),(0,front,H+.025),'pelvis'),('neck',(0,front,H+.025),necktop,'spine'),('head',necktop,headtip,'neck')]
    tailpts=[(0,back+.04,H+.025),(0,back+S['tail']*.55,H-.12),(0,back+S['tail'],H-.25)]
    for i in range(2):ad.append(('tail'+str(i+1),tailpts[i],tailpts[i+1],'pelvis' if i==0 else 'tail1'))
    chains={}
    for side,sign in [('L',1),('R',-1)]:
        x=sign*W*.74
        for kind,y in [('front',front),('hind',back)]:
            if kind=='front':pts=[(x,y,H),(x,y+.035,H*.55),(x,y-.025,.13),(x,y-.15,.055)]
            else:pts=[(x,y,H),(x,y-.20,H*.65),(x,y+.12,H*.30),(x,y+.035,.115),(x,y-.10,.05)]
            bn=[kind+'_'+n+'.'+side for n in (['upper','lower','paw'] if kind=='front' else ['thigh','shin','metatarsal','paw'])]
            chains[(kind,side)]=(bn,pts)
            for i,n in enumerate(bn):ad.append((n,pts[i],pts[i+1],('spine' if kind=='front' else 'pelvis') if i==0 else bn[i-1]))
    r=armature('RIG_'+species,ad,c);r['behavior']=S['behavior'];r['gait']=S['gait']
    bodypts=[(0,back+.12,H),(0,back,H),(0,0,H-.03),(0,front,H+.02),(0,front-.13,H+.03)]
    bodyrad=[(W*.55,W*.65),(W*.94,W*.90),(W*.88,W*.83),(W,W),(W*.55,W*.62)]
    if species=='Tiger':
        densepts=[];denserad=[]
        for i in range(4):
            for j in range(7):
                q=j/7;densepts.append(Vector(bodypts[i]).lerp(Vector(bodypts[i+1]),q));denserad.append(tuple(bodyrad[i][k]*(1-q)+bodyrad[i+1][k]*q for k in range(2)))
        densepts.append(bodypts[-1]);denserad.append(bodyrad[-1]);bodypts,bodyrad=densepts,denserad
    trunk=loft(species+'_Body',bodypts,bodyrad,S['mat'],c,10,'Y')
    if species=='Tiger':
        trunk.data.materials.append(M['stripe'])
        for p in trunk.data.polygons:
            band=p.index//10;around=p.index%10
            if band%4==1 and around not in [7,8]:p.material_index=1
    chain_skin(trunk,r,['pelvis','spine'],[(0,back,H),(0,0,H),(0,front,H+.025)])
    n=loft(species+'_Neck',[(0,front,H),necktop],[(W*.72,W*.76),(W*.50,W*.53)],S['mat'],c,8);rigid(n,r,'neck')
    h=ico(species+'_Head',(Vector(necktop)+Vector(headtip))*.5,(W*.65,S['head']*.75,W*.61),S['mat'],c,2);rigid(h,r,'head')
    muzzle=ico(species+'_Muzzle',headtip,(W*.43,S['head']*.43,W*.32),'bone' if species=='Tiger' else S['mat'],c,1);rigid(muzzle,r,'head')
    if species=='Wolf':
        for v in muzzle.data.vertices:v.co.y*=1.65;v.co.x*=.78;v.co.z*=.82
    nose=ico(species+'_Nose',(0,headtip[1]-S['head']*.32,headtip[2]),(W*.25,.035,.033),'eye',c);rigid(nose,r,'head')
    for side,sign in [('L',1),('R',-1)]:
        eye=ico(species+'_Eye.'+side,(sign*W*.55,necktop[1]-.11,necktop[2]+.025),(.018,.025,.018),'eye',c);rigid(eye,r,'head')
        earbase=(sign*W*.49,necktop[1]+.025,necktop[2]+W*.36)
        if species=='Tiger':ear=ico(species+'_Ear.'+side,earbase,(.075,.035,.075),S['mat'],c,2)
        else:ear=loft(species+'_Ear.'+side,[earbase,(sign*W*.69,necktop[1]+.06,earbase[2]+(.16 if species=='Deer' else .10))],[(.065,.04),(.012,.009)],S['mat'],c,5)
        rigid(ear,r,'head')
        for kind in ['front','hind']:
            bn,pts=chains[(kind,side)];rad=[]
            for i in range(len(pts)):
                rr=(W*.42 if i==0 else W*.28 if i==1 else W*.14)
                if species=='Deer':rr*=.72
                rad.append((rr,rr*.9))
            leg=loft(species+'_'+kind+'_leg.'+side,pts[:-1],rad[:-1],S['mat'],c,7);chain_skin(leg,r,bn,pts)
            foot=ico(species+'_'+kind+'_foot.'+side,(Vector(pts[-2])+Vector(pts[-1]))*.5,(W*.24,.105,.066 if species!='Deer' else .058),'leather' if species=='Deer' else S['mat'],c,1);rigid(foot,r,bn[-1])
            if species=='Deer':
                split=cube('Cloven_hoof_'+kind+'.'+side,(pts[-1][0],pts[-1][1]-.005,.055),(.008,.10,.07),'eye',c);rigid(split,r,bn[-1])
    tail=loft(species+'_Tail',tailpts,[(W*.30,W*.30),(W*.20,W*.20),(.025,.025)],S['mat'],c,7);chain_skin(tail,r,['tail1','tail2'],tailpts)
    if species=='Wolf':
        bib=ico('Wolf_Throat_ruff',(0,front-.14,H+.11),(W*.76,.15,.22),'wolf_light',c,1);rigid(bib,r,'neck')
    if False and species=='Tiger':
        # Superseded by integral face materials on the torso.
        for side,sign in [('L',1),('R',-1)]:
            for j in range(8):
                yy=back-.03-j*L*.09
                verts=[(sign*W*.93,yy-.04,H+.10),(sign*W*.985,yy+.025,H+.04),(sign*W*.88,yy+.065,H-.15),(sign*W*.72,yy+.018,H-.25)]
                stripe=mesh('Tiger_stripe_'+str(j)+'.'+side,verts,[(0,1,2,3)],'stripe',c);chain_skin(stripe,r,['pelvis','spine'],[(0,back,H),(0,0,H),(0,front,H+.025)])
    if species=='Deer':
        for side,sign in [('L',1),('R',-1)]:
            a=(sign*.10,necktop[1]+.035,necktop[2]+.09);b=(sign*.23,necktop[1]+.15,necktop[2]+.48)
            ant=beam('Antler_main.'+side,a,b,.035,'bone',c);rigid(ant,r,'head')
            for j in range(2):
                aa=Vector(a).lerp(Vector(b),.43+j*.24);bb=aa+Vector((sign*.13,-.09,.13))
                ant=beam('Antler_tine_'+str(j)+'.'+side,aa,bb,.022,'bone',c);rigid(ant,r,'head')
    def animal_frame(clip,t,r=r,ad=ad,chains=chains,S=S,species=species,tailpts=tailpts):
        moving=clip in ['Walk','Run'];run=clip=='Run';theta=2*math.pi*t
        bob=(-.04 if not run else -.12)+(.012 if not run else .03)*(1-math.cos(2*theta)) if moving else 0
        jump=.40*math.sin(math.pi*(t-.18)/.64) if clip=='Jump' and .18<t<.82 else 0
        attack=.09*math.sin(math.pi*t) if clip=='Attack' else 0
        z=bob+jump
        yaw=math.radians(90)*t*t*(3-2*t)*(1 if clip=='TurnLeft' else -1) if clip in ['TurnLeft','TurnRight'] else 0
        rot=Matrix.Rotation(yaw,4,'Z')
        def tr(p):return rot@Vector(p)+Vector((0,-attack,z))
        for bn,a,b,par in ad[:7]:
            if bn=='root':
                r.pose.bones[bn].matrix=rot@r.data.bones[bn].matrix_local;bpy.context.view_layer.update();continue
            aa,bb=tr(a),tr(b)
            if bn=='head' and clip=='Attack':bb.z-=.12*math.sin(math.pi*t)
            if bn.startswith('tail'):bb.x+=.025*math.sin(theta)
            pose_endpoints(r,bn,aa,bb)
        for (kind,side),(bn,pts) in chains.items():
            pp=list(map(Vector,pts));hip=pp[0]+Vector((0,-attack,z));ground=pp[-2].copy()
            # Diagonal gait at walk; fore/hind pairs separated in gallop.
            offset=(0 if (kind=='front')==(side=='L') else math.pi)
            if run:offset=(0 if kind=='front' else math.pi*.85)+(0 if side=='L' else .40)
            phase=theta+offset
            if moving:
                ground.y+=(.18 if not run else .33)*math.cos(phase)
                ground.z+=(.10 if not run else .22)*max(0,math.sin(phase))
            ground.z+=jump;ground.y-=attack
            if kind=='front':
                mid=ik2(hip,ground,(pp[1]-pp[0]).length,(pp[2]-pp[1]).length,(0,1,0))
                tt=[hip,mid,ground,ground+(pp[-1]-pp[-2])]
            else:
                # Raised hock behind the forward-facing stifle, not a backwards knee.
                hock=ground+(pp[2]-pp[3]);mid=ik2(hip,hock,(pp[1]-pp[0]).length,(pp[2]-pp[1]).length,(0,-1,0))
                tt=[hip,mid,hock,ground,ground+(pp[-1]-pp[-2])]
            for i,b in enumerate(bn):pose_endpoints(r,b,rot@tt[i],rot@tt[i+1])
    actions_for(r,animal_frame,species)
    manifest['rigs'][r.name]['behavior']=S['behavior']
    manifest['rigs'][r.name]['modularity']='Head, ears, body, neck, legs, feet, tail; same-species rig only. Antlers optional.'

# STATIC KIT: individual objects are standalone modules with local mounting origins.
bc=collection('BUILDING | 2m grid timber and limestone')
def wall(name,window=False,door=False):
    out=[]
    if door:
        for x in [-.72,.72]:out.append(cube(name+'_plaster_side',(x,0,1.15),(.56,.16,2.3),'plaster',bc))
        out.append(cube(name+'_lintel_fill',(0,0,2.16),(.88,.16,.28),'plaster',bc))
    elif window:
        for x in [-.73,.73]:out.append(cube(name+'_plaster_side',(x,0,1.15),(.54,.16,2.3),'plaster',bc))
        out.extend([cube(name+'_lower',(0,0,.50),(.92,.16,1),'plaster',bc),cube(name+'_upper',(0,0,2.04),(.92,.16,.52),'plaster',bc)])
        out.append(cube(name+'_window',(0,.025,1.40),(.82,.04,.75),'glass',bc))
        for x in [-.46,0,.46]:out.append(cube(name+'_mullion',(x,-.09,1.40),(.055,.075,.85),'wood',bc))
        for z in [.98,1.40,1.82]:out.append(cube(name+'_sill',(0,-.09,z),(.98,.13,.06),'wood',bc))
    else:out.append(cube(name+'_plaster',(0,0,1.15),(1.88,.16,2.3),'plaster',bc))
    for x in [-.96,.96]:out.append(cube(name+'_post',(x,0,1.15),(.12,.22,2.3),'wood',bc,.012))
    for z in [.10,2.25]:out.append(cube(name+'_rail',(0,0,z),(2,.22,.13),'wood',bc,.01))
    if not door and not window:out.append(beam(name+'_brace',(-.88,-.12,.2),(.88,-.12,2.17),.085,'wood',bc))
    return out
def join_parts(parts,name,c,pivot=(0,0,0)):
    bpy.ops.object.select_all(action='DESELECT')
    for o in parts:o.select_set(True)
    bpy.context.view_layer.objects.active=parts[0];bpy.ops.object.join();o=bpy.context.object;o.name=name
    SC.cursor.location=pivot;bpy.ops.object.origin_set(type='ORIGIN_CURSOR');o.asset_mark();return o
wallsolid=join_parts(wall('solid'),'Wall_Solid_2m',bc)
wallwindow=join_parts(wall('window',window=True),'Wall_Window_2m',bc)
walldoor=join_parts(wall('door',door=True),'Wall_Doorway_2m',bc)
doorparts=[cube('Door_board',(0,0,.99),(.82,.10,1.98),'wood_light',bc,.014)]
for z in [.34,1.63]:doorparts.append(cube('Door_iron_strap',(0,-.066,z),(.80,.035,.055),'iron',bc))
doorparts.append(ico('Door_handle',(.29,-.10,1.02),(.034,.025,.034),'iron',bc))
door=join_parts(doorparts,'Door_0p82m',bc,(-.41,0,0))
floor=cube('Floor_2x2m',(0,0,.04),(2,2,.08),'wood_light',bc,.01)
foundation=cube('Foundation_2x2m',(0,0,-.15),(2,2,.30),'stone',bc,.035)
roofparts=[]
for sign in [-1,1]:
    panel=mesh('Roof_slate',[(0,-1,1.12),(0,1,1.12),(sign*1.18,1,0),(sign*1.18,-1,0)],[(0,1,2,3)],'slate',bc);roofparts.append(panel)
    for row in range(6):
        xx=sign*(row+.5)*1.18/6;zz=1.12*(1-abs(xx)/1.18)
        for col in range(6):
            tile=cube('Slate_tile',(xx,-.84+col*.33,zz),(.24,.325,.028),'slate' if (row+col)%3 else 'stone',bc)
            tile.rotation_euler.y=sign*math.atan(1.12/1.18);roofparts.append(tile)
roof=join_parts(roofparts,'Roof_Gable_2m',bc)
gable=mesh('Gable_End_2m',[(-1,0,0),(1,0,0),(0,0,1.12)],[(0,1,2)],'plaster',bc)
chimney=cube('Chimney_Stone',(0,0,.8),(.42,.45,1.6),'stone',bc,.03)
for o in bc.objects:o['snap_grid_m']=2;o['pivot']='mounting origin';o['material_context']='Greyhaven late medieval'

pc=collection('PROPS | village household')
parts=[cube('Table_top',(0,0,.75),(1.2,.7,.09),'wood_light',pc,.02)]
for x in [-.48,.48]:
    for y in [-.23,.23]:parts.append(cube('Table_leg',(x,y,.36),(.085,.085,.72),'wood',pc,.01))
table=join_parts(parts,'Table_Oak',pc)
parts=[cube('Stool_seat',(0,0,.46),(.42,.42,.065),'wood_light',pc,.015)]
for x in [-.15,.15]:
    for y in [-.15,.15]:parts.append(beam('Stool_leg',(x*1.2,y*1.2,.025),(x,y,.43),.055,'wood',pc))
stool=join_parts(parts,'Stool',pc)
parts=[cube('Bed_frame',(0,0,.30),(.9,1.9,.18),'wood',pc,.02),cube('Bed_straw',(0,0,.43),(.82,1.8,.16),'linen',pc,.035),cube('Bed_blanket',(0,-.25,.53),(.84,1.2,.045),'oxblood',pc,.02),cube('Bed_pillow',(0,.63,.56),(.55,.32,.12),'linen',pc,.04)]
bed=join_parts(parts,'Bed_Straw',pc)
parts=[cube('Crate_body',(0,0,.30),(.6,.6,.6),'wood_light',pc,.01)]
for x in [-.25,.25]:parts.append(cube('Crate_band',(x,0,.30),(.065,.63,.63),'wood',pc))
crate=join_parts(parts,'Crate',pc)
barrel=loft('Barrel',[(0,0,0),(0,0,.08),(0,0,.35),(0,0,.62),(0,0,.70)],[(.23,.23),(.26,.26),(.29,.29),(.26,.26),(.23,.23)],'wood_light',pc,12)
parts=[barrel]
for z,rr in [(.10,.267),(.59,.27)]:
    bpy.ops.mesh.primitive_torus_add(major_segments=12,minor_segments=4,location=(0,0,z),major_radius=rr,minor_radius=.018)
    parts.append(finish(bpy.context.object,'Barrel_hoop','iron',pc))
barrel=join_parts(parts,'Barrel_Hooped',pc)
pot=loft('Clay_Pot',[(0,0,0),(0,0,.06),(0,0,.23),(0,0,.33),(0,0,.36)],[(.10,.10),(.16,.16),(.18,.18),(.11,.11),(.12,.12)],'oxblood',pc,10)
# Open vessel: delete the lid and add an inner lip for readable silhouette.
lid=max(pot.data.polygons,key=lambda p:p.center.z) if False else None
bowl=loft('Wood_Bowl',[(0,0,0),(0,0,.055),(0,0,.12)],[(.07,.07),(.13,.13),(.16,.16)],'wood_light',pc,10)
for vessel in [pot,bowl]:
    import bmesh
    bm=bmesh.new();bm.from_mesh(vessel.data)
    top=max(bm.faces,key=lambda f:f.calc_center_median().z);bmesh.ops.delete(bm,geom=[top],context='FACES')
    bm.to_mesh(vessel.data);bm.free()
    sol=vessel.modifiers.new('Vessel thickness','SOLIDIFY');sol.thickness=.012
    bpy.context.view_layer.objects.active=vessel;bpy.ops.object.modifier_apply(modifier=sol.name)
parts=[beam('Axe_handle',(0,0,.03),(0,0,.85),.045,'wood_light',pc),cube('Axe_head',(.09,0,.73),(.25,.06,.18),'iron',pc,.02)]
axe=join_parts(parts,'Tool_Axe',pc)
parts=[beam('Pick_handle',(0,0,.03),(0,0,.85),.045,'wood_light',pc),beam('Pick_head',(-.23,0,.73),(.23,0,.85),.055,'iron',pc)]
pick=join_parts(parts,'Tool_Pickaxe',pc)
parts=[beam('Sword_grip',(0,0,0),(0,0,.16),.035,'leather',pc),cube('Sword_guard',(0,0,.17),(.22,.035,.035),'iron',pc),loft('Sword_blade',[(0,0,.19),(0,0,.73),(0,0,.83)],[(.045,.012),(.032,.01),(.001,.001)],'iron',pc,4)]
sword=join_parts(parts,'Weapon_Sword',pc)
parts=[cube('Lantern_base',(0,0,.04),(.22,.20,.07),'iron',pc,.015),cube('Lantern_glow',(0,0,.22),(.14,.13,.28),'amber',pc)]
for x in [-.09,.09]:
    for y in [-.08,.08]:parts.append(beam('Lantern_bar',(x,y,.07),(x,y,.39),.018,'iron',pc))
parts.append(ico('Lantern_cap',(0,0,.40),(.15,.14,.08),'iron',pc,1))
lantern=join_parts(parts,'Lantern_Warm',pc)

nc=collection('NATURE | cold forest and black lake')
def tree(name,pine=False):
    parts=[]
    parts.append(loft(name+'_trunk',[(0,0,0),(.05,.02,1),(.02,.04,2.25),(0,.04,3.2)],[(.20,.18),(.15,.14),(.09,.08),(.035,.03)],'wood',nc,7))
    if pine:
        for z,rr in [(1.35,1.0),(1.95,.85),(2.55,.64),(3.1,.40)]:
            parts.append(loft('Pine_foliage',[(0,0,z),(0,0,z+.95)],[(rr,rr),(.025,.025)],'leaf',nc,7))
    else:
        for i in range(7):
            a=i*2.399;loc=(.66*math.cos(a),.62*math.sin(a),2.45+(i%3)*.33)
            parts.append(beam('Oak_branch',(.03,0,1.7),loc,.08,'wood',nc))
            parts.append(ico('Oak_crown',loc,(.83,.76,.66),'leaf' if i%2 else 'leaf_light',nc,1))
    return join_parts(parts,name,nc)
oak=tree('Tree_Oak');pine=tree('Tree_Pine',True)
parts=[]
for i in range(14):
    x,y=random.uniform(-.25,.25),random.uniform(-.25,.25);h=random.uniform(.18,.42)
    parts.append(mesh('Grass_blade',[(x-.018,y,0),(x+.018,y,0),(x+.05,y+.04,h)],[(0,1,2)],'grass',nc))
grass=join_parts(parts,'Grass_Tuft',nc)
parts=[]
for i in range(7):
    x,y=random.uniform(-.2,.2),random.uniform(-.2,.2);h=random.uniform(.65,1.05)
    parts.append(beam('Reed_stalk',(x,y,0),(x+.025,y,h),.012,'grass',nc))
    parts.append(ico('Reed_black_tip',(x+.025,y,h),(.025,.025,.14),'crystal',nc,1))
reeds=join_parts(parts,'Reeds_Black',nc)
rock=ico('Rock_Limestone',(0,0,.25),(.7,.5,.4),'stone',nc,1)
parts=[]
for i in range(5):
    a=i*2.4;x,y=.20*math.cos(a),.20*math.sin(a)
    parts.append(loft('Crystal_shard',[(x,y,0),(x,y,.3),(x+.06,y,.6+random.random()*.35)],[(.10,.10),(.105,.10),(.001,.001)],'crystal',nc,5))
crystal=join_parts(parts,'Black_Crystal_Cluster',nc)
ground=cube('Ground_Tile_2m',(0,0,-.04),(2,2,.08),'earth',nc)

# Blender-native tileable material graphs, exported later as baked PBR textures.
terrain_mats=[]
for name,col,scale in [('Terrain_DampEarth',(.21,.16,.10),12),('Terrain_Moss',(.19,.25,.12),18),('Terrain_Gravel',(.31,.33,.31),35),('Timber_Weathered',(.25,.14,.065),7)]:
    mat=bpy.data.materials.new(name);mat.use_nodes=True;nt=mat.node_tree;bs=nt.nodes.get('Principled BSDF')
    tex=nt.nodes.new('ShaderNodeTexNoise');tex.inputs['Scale'].default_value=scale;tex.inputs['Detail'].default_value=3
    coord=nt.nodes.new('ShaderNodeTexCoord');nt.links.new(coord.outputs['UV'],tex.inputs['Vector'])
    ramp=nt.nodes.new('ShaderNodeValToRGB');ramp.color_ramp.elements[0].color=(*(v*.6 for v in col),1);ramp.color_ramp.elements[1].color=(*(min(1,v*1.4) for v in col),1)
    nt.links.new(tex.outputs['Fac'],ramp.inputs['Fac']);nt.links.new(ramp.outputs['Color'],bs.inputs['Base Color'])
    bump=nt.nodes.new('ShaderNodeBump');bump.inputs['Strength'].default_value=.22;bump.inputs['Distance'].default_value=.035
    nt.links.new(tex.outputs['Fac'],bump.inputs['Height']);nt.links.new(bump.outputs['Normal'],bs.inputs['Normal']);bs.inputs['Roughness'].default_value=.93
    mat.asset_mark();terrain_mats.append(mat)
ground.data.materials.clear();ground.data.materials.append(terrain_mats[0])

def select_only(objects):
    bpy.ops.object.select_all(action='DESELECT')
    for o in objects:o.hide_set(False);o.select_set(True)
    bpy.context.view_layer.objects.active=objects[0]
def export_collection(c,name,animated=False):
    objects=[o for o in c.objects if o not in variants and not o.name in ['Body_pelvis','Body_chest']]
    select_only(objects)
    kw=dict(filepath=str(BASE/'exports'/(name+'.glb')),export_format='GLB',use_selection=True,export_animations=animated,export_yup=True,export_materials='EXPORT',export_extras=True)
    if animated:kw.update(export_animation_mode='NLA_TRACKS',export_nla_strips_merged_animation_name='Default',export_anim_slide_to_zero=True)
    bpy.ops.export_scene.gltf(**kw)
    if animated:
        bpy.ops.export_scene.fbx(filepath=str(BASE/'exports'/(name+'.fbx')),use_selection=True,object_types={'ARMATURE','MESH'},add_leaf_bones=False,bake_anim=True,bake_anim_use_all_actions=False,bake_anim_use_nla_strips=True,bake_anim_simplify_factor=0,axis_forward='-Z',axis_up='Y',path_mode='AUTO')

# Save isolated edit-ready .blend libraries at their original assembly coordinates.
for r in rigs:
    for tr in r.animation_data.nla_tracks:tr.mute=False
    c=r.users_collection[0]
    export_collection(c,r.name.replace('RIG_',''),True)
    for tr in r.animation_data.nla_tracks:tr.mute=True
    bpy.data.libraries.write(str(BASE/'source'/(r.name.replace('RIG_','')+'.blend')),{c},fake_user=True)
    for pb in r.pose.bones:pb.matrix_basis=Matrix.Identity(4)
    for o in variants:o.hide_set(True)

# Each static module exports with its mounting pivot at zero; no overlapping kit export.
static_objects=list(bc.objects)+list(pc.objects)+list(nc.objects)
for o in static_objects:
    if o!=door:
        select_only([o]);SC.cursor.location=(0,0,0);bpy.ops.object.origin_set(type='ORIGIN_CURSOR')
    old=o.location.copy();o.location=(0,0,0);select_only([o])
    bpy.ops.export_scene.gltf(filepath=str(BASE/'exports'/(o.name+'.glb')),export_format='GLB',use_selection=True,export_animations=False,export_extras=True)
    manifest['static'].append({'name':o.name,'file':o.name+'.glb','triangles':sum(len(p.vertices)-2 for p in o.data.polygons),'snap_grid_m':o.get('snap_grid_m',None)})
    o.location=old
for c in [bc,pc,nc]:bpy.data.libraries.write(str(BASE/'source'/(c.name.split(' |')[0].title()+'.blend')),{c},fake_user=True)

# Tileable 512px swatches: exactly periodic colour, roughness and tangent-space normal maps.
texdir=BASE/'exports'/'textures';texdir.mkdir(exist_ok=True)
for mat in terrain_mats:
    col=mat.node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value[:3]
    ramp=next(n for n in mat.node_tree.nodes if n.type=='VALTORGB');col=tuple((ramp.color_ramp.elements[0].color[k]+ramp.color_ramp.elements[1].color[k])*.5 for k in range(3))
    size=512
    def height(x,y):
        return .5+.12*math.sin(2*math.pi*(3*x+2*y))+.09*math.sin(2*math.pi*(11*x-7*y))+.045*math.cos(2*math.pi*(27*x+19*y))
    for channel in ['BaseColor','Roughness','Normal']:
        img=bpy.data.images.new(mat.name+'_'+channel,width=size,height=size,alpha=True);pixels=[]
        if channel!='BaseColor':img.colorspace_settings.name='Non-Color'
        for y in range(size):
            for x in range(size):
                u,v=x/size,y/size;h=height(u,v)
                if channel=='BaseColor':rgb=tuple(max(0,min(1,k*(.65+.7*h))) for k in col)
                elif channel=='Roughness':rgb=(.78+.18*h,)*3
                else:
                    dx=(height(u+1/size,v)-height(u-1/size,v))*2;dy=(height(u,v+1/size)-height(u,v-1/size))*2
                    n=Vector((-dx,-dy,1)).normalized();rgb=tuple(k*.5+.5 for k in n)
                pixels.extend((*rgb,1))
        img.pixels.foreach_set(pixels);img.filepath_raw=str(texdir/(img.name+'.png'));img.file_format='PNG';img.save();img.pack()
    # Make an engine-neutral material using the provided maps; native graph remains separately.
    portable=bpy.data.materials.new(mat.name+'_PBR');portable.use_nodes=True;nt=portable.node_tree;bs=nt.nodes.get('Principled BSDF')
    for channel,socket in [('BaseColor','Base Color'),('Roughness','Roughness'),('Normal','Normal')]:
        node=nt.nodes.new('ShaderNodeTexImage');node.image=bpy.data.images[mat.name+'_'+channel]
        if channel=='Normal':
            nm=nt.nodes.new('ShaderNodeNormalMap');nt.links.new(node.outputs['Color'],nm.inputs['Color']);nt.links.new(nm.outputs['Normal'],bs.inputs[socket])
        else:nt.links.new(node.outputs['Color'],bs.inputs[socket])
    portable.asset_mark()
    tile=cube(mat.name+'_PBR_Tile',(0,0,0),(2,2,.05),'earth',nc);tile.data.materials.clear();tile.data.materials.append(portable)
    # UVs repeat every two metres on these samples.
    for uv in tile.data.uv_layers.active.data:uv.uv=(uv.uv.x/2+.5,uv.uv.y/2+.5)
    select_only([tile]);bpy.ops.export_scene.gltf(filepath=str(BASE/'exports'/(tile.name+'.glb')),export_format='GLB',use_selection=True,export_animations=False)
    tile.hide_render=True;tile.hide_set(True)
bpy.data.libraries.write(str(BASE/'source'/'Terrain_Materials.blend'),set(terrain_mats)|{m for m in bpy.data.materials if m.name.endswith('_PBR')},fake_user=True)

# Review stage. Library rigs stay at the origin internally; move the complete assemblies.
for r,offset in zip(rigs,[(-2.8,-2.4,0),(-.9,-2.1,0),(1.1,-2.1,0),(3.1,-2.1,0)]):
    r.location=offset
    for o in r.users_collection[0].objects:
        if o.type=='MESH' and o.name in ['Body_pelvis','Body_chest']:o.hide_render=True;o.hide_set(True)
for i,o in enumerate(static_objects):
    o.location=(20+i*3,0,0);o.hide_render=True;o.hide_set(True)
preview=collection('PREVIEW | assembled village corner')
def instance(src,loc,rot=0):
    o=src.copy();o.data=src.data;preview.objects.link(o);o.hide_render=False;o.hide_set(False);o.location=loc;o.rotation_euler=(0,0,rot);return o
# Small 2 x 4m house with genuine wall openings and a hinged door.
for y in [1,3]:
    instance(foundation,(0,y,0));instance(floor,(0,y,0));instance(roof,(0,y,2.3))
    for x in [-1,1]:instance(wallwindow,(x,y,0),math.pi/2)
instance(walldoor,(0,0,0));instance(wallsolid,(0,4,0));instance(door,(-.41,-.03,0),-.30)
instance(gable,(0,-.01,2.3));instance(gable,(0,4.01,2.3));instance(chimney,(.52,2.6,2.4))
for src,loc in [(table,(-2,1,.0)),(stool,(-2.4,.4,0)),(crate,(-1.7,2,0)),(barrel,(-2.5,2.2,0)),(lantern,(-2,1,.81)),(axe,(-1.5,2.1,.6)),(pot,(-1.8,1,.81)),(bowl,(-2.3,1,.81)),(oak,(-3.8,3,0)),(pine,(3.1,3.6,0)),(rock,(3,1.7,0)),(reeds,(3.8,.3,0)),(crystal,(3.2,.5,0))]:instance(src,loc)
for x,y in [(-3,0),(2,0),(3,-.5),(-3,2),(2.7,2),(4,1),(-1,-1)]:instance(grass,(x,y,0))
stage=cube('Review_ground',(0,1,-.08),(11,10,.12),'earth',preview,.03)
stage.data.materials.clear();stage.data.materials.append(terrain_mats[0])

# Attach a sword to the humanoid hand as optional accessory, using a bone constraint.
weapon=sword.copy();weapon.data=sword.data;hc.objects.link(weapon);weapon.name='Accessory_Sword_preview';weapon.hide_render=False;weapon.hide_set(False)
weapon.location=(0,0,0);rigid(weapon,human,'hand.R')
# Mesh is authored in armature space and aligned at the grip socket.
for v in weapon.data.vertices:pass
# The preview attachment uses its own mesh so the source prop stays intact.
weapon.data=sword.data.copy()
for v in weapon.data.vertices:v.co+=Vector((-.49,-.025,.83))

def camera_at(loc,target,ortho=12):
    bpy.ops.object.camera_add(location=loc);cam=bpy.context.object;move_collection(cam,preview)
    cam.rotation_euler=(Vector(target)-cam.location).to_track_quat('-Z','Y').to_euler();cam.data.type='ORTHO';cam.data.ortho_scale=ortho;SC.camera=cam;return cam
cam=camera_at((9,-13,10),(0,.7,1),12)
for loc,energy,size,col in [((1,-5,9),1800,7,(1,.82,.63)),((-6,0,5),1100,6,(.58,.73,1)),((3,6,7),2000,5,(.85,.93,1))]:
    bpy.ops.object.light_add(type='AREA',location=loc);light=bpy.context.object;move_collection(light,preview)
    light.data.energy=energy;light.data.shape='DISK';light.data.size=size;light.data.color=col
    light.rotation_euler=(Vector((0,1,0))-light.location).to_track_quat('-Z','Y').to_euler()
SC.render.engine='CYCLES';SC.cycles.samples=32;SC.cycles.use_denoising=True
SC.render.resolution_x=1600;SC.render.resolution_y=1200;SC.render.resolution_percentage=100
SC.view_settings.view_transform='AgX';SC.render.image_settings.file_format='PNG'
SC.frame_set(1)
SC.render.filepath=str(BASE/'previews'/'01_village_overview.png');bpy.ops.render.render(write_still=True)

# Character sheet with readable silhouettes at a much closer view.
for o in preview.objects:
    if o.type=='MESH':o.hide_render=True
cam.location=(5,-9,4);cam.rotation_euler=(Vector((.1,-2.1,.85))-cam.location).to_track_quat('-Z','Y').to_euler();cam.data.ortho_scale=8
SC.render.resolution_x=1800;SC.render.resolution_y=900
SC.render.filepath=str(BASE/'previews'/'02_rigged_characters.png');bpy.ops.render.render(write_still=True)

# Six poses of each rig, rendered as contact sheets without adding duplicate rigs to source.
for r in rigs:
    for rr in rigs:rr.hide_render=(rr!=r)
    for rr in rigs:
        for o in rr.users_collection[0].objects:
            if o.type=='MESH':o.hide_render=(rr!=r or o in variants or o.name in ['Body_pelvis','Body_chest'])
    target=Vector(r.location)+Vector((0,0,.9));cam.location=target+Vector((3,-5,2.5));cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler();cam.data.ortho_scale=3.2
    SC.render.resolution_x=640;SC.render.resolution_y=640
    r.animation_data.action=next(a for a in bpy.data.actions if a.name==r.name.replace('RIG_','').replace('Human_7H','Human')+'|Walk')
    for f in [1,9,17,25]:
        SC.frame_set(f);SC.render.filepath=str(BASE/'previews'/(r.name+'_walk_'+str(f)+'.png'));bpy.ops.render.render(write_still=True)
    r.animation_data.action=None
    for pb in r.pose.bones:pb.matrix_basis=Matrix.Identity(4)
for r in rigs:
    r.hide_render=False
    for o in r.users_collection[0].objects:
        if o.type=='MESH':o.hide_render=(o in variants or o.name in ['Body_pelvis','Body_chest'])
for o in preview.objects:
    if o.type=='MESH':o.hide_render=False
cam.location=(9,-13,10);cam.rotation_euler=(Vector((0,.7,1))-cam.location).to_track_quat('-Z','Y').to_euler();cam.data.ortho_scale=12
SC.render.resolution_x=1600;SC.render.resolution_y=1200;SC.frame_set(1)
SC.frame_end=61
for r in rigs:
    r['preview_instructions']='NLA tracks muted for assembly view. Solo exactly one track or assign an Action in Dope Sheet.'
    for tr in r.animation_data.nla_tracks:tr.mute=True
manifest['notes']=['Original modular kits are at zero in individual source .blend libraries.', 'Master file is a display assembly; use individual library or exports for origin-correct assets.', 'Behaviour labels describe art variants, not game AI.', 'No game source or integration modified.']
(BASE/'documentation'/'asset_manifest.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2),encoding='utf-8')
bpy.ops.wm.save_as_mainfile(filepath=str(BASE/'Greyhaven_Starter.blend'))
print('GREYHAVEN_BUILD_COMPLETE',flush=True)

