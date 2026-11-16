"""Read-only asset checks, except the JSON report inside this pack."""
import bpy, json, struct, math
from pathlib import Path
from mathutils import Matrix
BASE=Path(__file__).resolve().parents[1]
report={'glb':{},'rigs':{},'errors':[]}
for p in sorted((BASE/'exports').glob('*.glb')):
    data=p.read_bytes();magic,version,total=struct.unpack_from('<4sII',data)
    assert magic==b'glTF' and version==2 and total==len(data),p.name
    length,kind=struct.unpack_from('<II',data,12)
    d=json.loads(data[20:20+length])
    animations=[a.get('name') for a in d.get('animations',[])]
    report['glb'][p.name]={'bytes':len(data),'meshes':len(d.get('meshes',[])),'skins':len(d.get('skins',[])),'animations':animations}
    if p.stem in ['Human_7H','Wolf','Tiger','Deer']:
        if not d.get('skins'):report['errors'].append(p.name+': no skin')
        for required in ['Walk','Run','TurnLeft','TurnRight','Attack','Jump']:
            if not any(required in (n or '') for n in animations):report['errors'].append(p.name+': missing '+required)

bpy.ops.wm.open_mainfile(filepath=str(BASE/'Greyhaven_Starter.blend'))
for r in [o for o in bpy.data.objects if o.type=='ARMATURE']:
    issues=[];meshes=[o for o in bpy.data.objects if o.type=='MESH' and o.parent==r]
    for o in meshes:
        for v in o.data.vertices:
            total=sum(g.weight for g in v.groups)
            if abs(total-1)>.001:issues.append(o.name+': unnormalised weight');break
    samples={}
    prefix='Human' if r.name=='RIG_Human_7H' else r.name.replace('RIG_','')
    for clip in ['Walk','Run','TurnLeft','Attack','Jump']:
        act=bpy.data.actions.get(prefix+'|'+clip);r.animation_data.action=act
        frames=[1,int(act.frame_range[1]//2),int(act.frame_range[1])]
        sample=[]
        for f in frames:
            bpy.context.scene.frame_set(f);bpy.context.view_layer.update()
            tails={pb.name:list(pb.tail) for pb in r.pose.bones}
            maxgap=0
            for pb in r.pose.bones:
                if pb.parent and any(x in pb.name for x in ['shin.','foot.','lower.','paw.','metatarsal.']):
                    maxgap=max(maxgap,(pb.head-pb.parent.tail).length)
            sample.append({'frame':f,'root_yaw_deg':math.degrees(r.pose.bones['root'].matrix.to_euler().z),'max_leg_joint_gap_m':maxgap,'head_tail':tails['head']})
            if maxgap>.03:issues.append(clip+': leg joint gap '+str(round(maxgap,4)))
        if clip=='TurnLeft' and abs(sample[-1]['root_yaw_deg']-90)>.1:issues.append('TurnLeft: root yaw is not 90 degrees')
        samples[clip]=sample
        r.animation_data.action=None
    report['rigs'][r.name]={'meshes':len(meshes),'triangles':sum(len(p.vertices)-2 for o in meshes for p in o.data.polygons),'bones':len(r.data.bones),'weight_issues':issues,'samples':samples}
    report['errors'].extend(issues)
(BASE/'documentation'/'validation_report.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
print(json.dumps(report,indent=2),flush=True)
