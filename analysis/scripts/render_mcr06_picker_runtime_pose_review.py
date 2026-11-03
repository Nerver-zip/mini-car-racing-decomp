import hashlib, json, sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'analysis/scripts'))
from calibrate_mcr06_picker_projection import load_frame, projection
from score_mcr06_picker_silhouette import picker_mask, normalize_mask, iou, scale_preserving_fit
from score_mcr06_picker_single_fit import mask_overlay
POSE_RUN=ROOT/'analysis/raw/runtime-traces/mcr03/followup/20261102T181754Z-1136256'
MATERIAL_RUN=ROOT/'analysis/raw/runtime-traces/mcr03/followup/20261102T182639Z-1138281'
PROBE_REPORT=MATERIAL_RUN/'runtime-picker-material-visibility-probe.json'
CASES=[
 {'capture':45,'runtime_angle':114,'label':'row2 / sampled 114 deg','original':POSE_RUN/'picker-45s.png','sweeps':{0:ROOT/'analysis/raw/mcr06-runtime-pose-114-model2-v0-20261102',8:ROOT/'analysis/raw/mcr06-runtime-pose-114-model2-v8-20261102'},'angle_images':{112:'angle-112-step-01.png',114:'angle-114-step-02.png',116:'angle-116-step-03.png'}},
 {'capture':49,'runtime_angle':286,'label':'row2 / sampled 286 deg','original':POSE_RUN/'picker-49s.png','sweeps':{0:ROOT/'analysis/raw/mcr06-runtime-pose-286-model2-v0-20261102',8:ROOT/'analysis/raw/mcr06-runtime-pose-286-model2-v8-20261102'},'angle_images':{284:'angle-284-step-01.png',286:'angle-286-step-02.png',288:'angle-288-step-03.png'}},
]
SCALES=[round(.75+i*.01,6) for i in range(51)]; XS=range(-18,19); YS=range(-14,15)
def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()
def best_fit(target, frame):
 best=(-1,None,None,None)
 for scale in SCALES:
  for dx in XS:
   for dy in YS:
    score=iou(target,projection(frame,scale,dx,dy))
    candidate=(score,-abs(scale-1)-abs(dx)-abs(dy),-abs(dx)-abs(dy))
    if candidate>best[0:3]: best=(candidate[0],candidate[1],candidate[2],(scale,dx,dy))
 return best

def loadfont(size,bold=False):
 p=Path('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf' if bold else '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf')
 return ImageFont.truetype(str(p),size) if p.exists() else ImageFont.load_default()

reports=[]; cards=[]
for case in CASES:
 target=picker_mask(case['original']); target_norm=normalize_mask(target)
 angles={}
 for variant,folder in case['sweeps'].items():
  angle_rows=[]
  for angle,name in case['angle_images'].items():
   frame=load_frame(folder/name)
   shape=iou(target_norm,normalize_mask(frame.silhouette))
   bounds=target.getbbox(); tc=((bounds[0]+bounds[2]-1)/2,(bounds[1]+bounds[3]-1)/2)
   target_offset=(tc[0]-83.5,tc[1]-41.5)
   centered=scale_preserving_fit(target,frame.silhouette,target_offset,frame.offset)
   unit=iou(target,projection(frame,1.0,0,0))
   angle_rows.append({'angle':angle,'file':name,'normalized_shape_iou':round(shape,6),'scale_preserving_centered_iou':centered['scale_preserving_iou'],'bbox_width_ratio':centered['bbox_width_ratio'],'bbox_height_ratio':centered['bbox_height_ratio'],'unit_projection_iou':round(unit,6)})
  angles[variant]=angle_rows
 # Best angle by normalized silhouette within +/-2 degrees of the sampled process angle.
 v8_frames=[]
 for a,n in case['angle_images'].items():
  if abs(a-case['runtime_angle'])<=2:
   frame=load_frame(case['sweeps'][8]/n)
   shape=iou(target_norm,normalize_mask(frame.silhouette))
   v8_frames.append((shape,-abs(a-case['runtime_angle']),a,frame))
 _,_,fit_yaw,fit_frame=max(v8_frames,key=lambda x:(x[0],x[1]))
 unit_iou=iou(target,projection(fit_frame,1,0,0))
 fit=best_fit(target,fit_frame)
 fit_iou,_,_,transform=fit
 scale,dx,dy=transform
 comparisons={}
 for variant,rows in angles.items():
  exact=next(r for r in rows if r['angle']==case['runtime_angle'])
  near=max((r for r in rows if abs(r['angle']-case['runtime_angle'])<=2),key=lambda r:(r['normalized_shape_iou'],-abs(r['angle']-case['runtime_angle'])))
  comparisons[str(variant)]={'exact_sampled_yaw':exact,'best_within_2_degrees':near}
 comparisons['8']['fixed_yaw_local_fit']={'yaw':fit_yaw,'unit_projection_iou':round(unit_iou,6),'local_fit_iou':round(fit_iou,6),'delta':round(fit_iou-unit_iou,6),'uniform_scale':round(scale,3),'translation_px':[dx,dy]}
 reports.append({'reference_capture':str(case['original'].relative_to(ROOT)),'reference_sha256':sha(case['original']),'pose_source_run':str(POSE_RUN.relative_to(ROOT)),'runtime_sampled_angle_degrees':case['runtime_angle'],'renderer_row':2,'runtime_variant':8,'material_binding_source_run':str(MATERIAL_RUN.relative_to(ROOT)),'material_probe_report_sha256':sha(PROBE_REPORT),'comparisons':comparisons})
 panels=[]
 for heading,frame,transform_value in [
  ('Original reference',None,None),
  ('Variant 0 / unit pose',load_frame(case['sweeps'][0]/case['angle_images'][fit_yaw]),(1.0,0,0)),
  ('Variant 8 / unit pose',fit_frame,(1.0,0,0)),
  ('Variant 8 / local fit',fit_frame,(scale,dx,dy)),
 ]:
  candidate=projection(frame,*transform_value) if frame else None
  base=mask_overlay(target,candidate)
  panels.append((heading,base.resize((336,168),Image.Resampling.NEAREST)))
 cards.append((case,panels,fit_iou,unit_iou,fit_yaw,scale,dx,dy))

outjson=ROOT/'analysis/raw/mcr06-picker-runtime-pose-fit-review-20261102.json'
outjson.write_text(json.dumps({'schema':'mcr06-runtime-pose-projection-review.v1','comparison_status':'pose-bounded silhouette diagnostic','pose_source_run':str(POSE_RUN.relative_to(ROOT)),'material_and_visibility_source_run':str(MATERIAL_RUN.relative_to(ROOT)),'runtime_material_binding':'in a separate isolated row-2 run, exact matching of all seven live texture sample buffers identified DAT 261 / variant 8','runtime_visibility':'in that separate row-2 run, the renderer had mask 0x6; 240 row records were readable at both captures, all flags were zero, and no rows were suppressed','limitations':['pose screenshots and live-material samples come from separate isolated runs','pose process memory was read after scheduled screenshots, not frame-locked','recorded angle is used as the center of a +/-2 degree comparison window','binary silhouettes only; no textured pixel, lighting, depth, background, or native raster parity claim','scale and translation fit is an empirical screen-space diagnostic'], 'cases':reports},indent=2)+'\n')

W=24+4*360+24; H=90+2*230+74
img=Image.new('RGB',(W,H),(17,24,39));d=ImageDraw.Draw(img); title=loadfont(26,True); head=loadfont(15,True); note=loadfont(12)
d.text((24,16),'MCR-06 Runtime-Selected Vehicle Projection Review',font=title,fill=(241,245,249))
d.text((24,54),'Separate isolated row-2 sample confirmed DAT 261 / variant 8 from seven live texture buffers',font=note,fill=(189,199,214))
for ri,(case,panels,fit,unit,yaw,scale,dx,dy) in enumerate(cards):
 y=90+ri*230
 d.text((24,y-20),f"Capture {case['capture']}s  |  sampled yaw {case['runtime_angle']} deg  |  viewer fit yaw {yaw} deg",font=head,fill=(241,245,249))
 for ci,(heading,panel) in enumerate(panels):
  x=24+ci*360
  d.rounded_rectangle((x,y,x+344,y+210),radius=8,fill=(31,41,55),outline=(71,85,105),width=2)
  d.text((x+10,y+8),heading,font=head,fill=(235,239,245))
  img.paste(panel,(x+4,y+34))
  if ci==2: d.text((x+10,y+196),f'unit IoU {unit:.3f}',font=note,fill=(189,199,214))
  if ci==3: d.text((x+10,y+196),f'fit IoU {fit:.3f} | scale {scale:.3f} | shift ({dx:+d},{dy:+d})',font=note,fill=(189,199,214))
d.text((24,H-54),'Coral: reference only   Cyan: viewer only   White: overlap',font=note,fill=(189,199,214))
d.text((24,H-32),'Pose and material samples are separate runs; yaw reads followed capture. Fits are diagnostic only.',font=note,fill=(189,199,214))
outpng=ROOT/'analysis/raw/mcr06-picker-runtime-pose-fit-review-20261102.png';img.save(outpng,optimize=True)
print(outjson)
for case in reports:
 print('capture',case['runtime_sampled_angle_degrees'])
 for v,vals in case['comparisons'].items():
  print(' variant',v,vals)
print(outpng)
