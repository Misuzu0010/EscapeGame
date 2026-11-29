// 在项目根运行：node Tools/Editor/configure_yuno_stop_ik.cjs
// --preflight 仅采样；--verify 仅读回已装配的节点与曲线。工具不会主动编译 UE 或启动 PIE。
const fs = require('node:fs');
const path = require('node:path');
const {rpc, read, set, project, asset} = require('./configure_yuno_jump_start.cjs');
const marker = '尤诺停步 IK：';
const machine = 'MainLocomotion';
const curves = ['Yuno_FootSpeed_L', 'Yuno_FootSpeed_R', 'Yuno_StopIKWeight', 'Yuno_StopEntryPhase'];

async function python(code) {
  const res = await rpc('execute_python', {code});
  const line = res.log_output.find(x => x.output.startsWith('YUNO_IK='));
  if (!line || res.logErrorCount) throw Error(JSON.stringify(res.log_output));
  return JSON.parse(line.output.slice(8));
}

const source = `import unreal as u, json, math
BP = '${asset}'
CURVES = ${JSON.stringify(curves)}
bp = u.load_asset(BP)
mesh = u.load_asset('/Game/ThirdPerson/PersonalCharacter/Yuno/SK_尤诺')
lib = u.AnimationLibrary
kind = u.RawCurveTrackTypes.RCT_FLOAT
samples = {}
for state in ['Run_Loop', 'Run_End']:
    graph = u.BlueprintEditorLibrary.find_graph(bp, state)
    nodes = [n for n in u.ObjectIterator(u.AnimGraphNode_BlendSpacePlayer) if n.get_outer() == graph]
    if len(nodes) != 1:
        raise RuntimeError('预期每个状态只有一个 BlendSpace 播放器：' + state)
    bs = nodes[0].get_editor_property('node').get_editor_property('blend_space')
    for sample in bs.get_editor_property('sample_data'):
        a = sample.get_editor_property('animation')
        if a and a.get_name().startswith(('AS_Run_', 'AS_Walk_')):
            samples[a.get_name()] = a
def say(data):
    print('YUNO_IK=' + json.dumps(data, ensure_ascii=False, separators=(',',':')))
`;

async function inspect() {
  return python(source + `
dirty = {p.get_path_name() for p in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
targets = {BP, *(a.get_path_name().split('.')[0] for a in samples.values())}
say(dict(pie=bool(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()),
         dirty=sorted(dirty & targets), samples={n:a.get_path_name() for n,a in samples.items()},
         existing={n:[str(c) for c in lib.get_animation_curve_names(a,kind) if str(c) in CURVES] for n,a in samples.items()}))
`);
}

async function sample() {
  return python(source + `
e = u.AnimPoseExtensions
opt = u.AnimPoseEvaluationOptions(optional_skeletal_mesh=mesh, extract_root_motion=False)
bones = ['尤诺','左足首D','左足先EX','右足首D','右足先EX']
out = {}
for name,a in samples.items():
    length = a.get_play_length()
    count = round(length * 60)
    positions = []
    for i in range(count+1):
        pose = e.get_anim_pose_at_time(a, i * length / count, opt)
        positions.append([[round(v.x,3),round(v.y,3),round(v.z,3)] for v in
                          [e.get_bone_pose(pose,b,u.AnimPoseSpaces.WORLD).translation for b in bones]])
    out[name] = dict(length=length, positions=positions)
say(out)
`);
}

const sub = (a,b) => a.map((v,i) => v-b[i]);
const norm = a => Math.hypot(...a);
function features({length, positions}, loop) {
  const last = positions.length-1;
  const dt = length / last;
  const cycle = sub(positions[last][0],positions[0][0]);
  return positions.map((f,i) => {
    const frame = k => {
      if (loop && k < 0) return positions[k+last].map(p=>sub(p,cycle));
      if (loop && k > last) return positions[k-last].map(p=>p.map((v,j)=>v+cycle[j]));
      return positions[Math.max(0,Math.min(last,k))];
    };
    const lo = frame(i-1), hi = frame(i+1);
    const invDt = 1 / ((loop || (i>0 && i<last)) ? 2*dt : dt);
    // 原动画根位移保留在采样里，支撑脚的前掌在此空间中应接近静止。
    const speed = [2,4].map(j => {
      const v = norm(sub(hi[j],lo[j])) * invDt;
      const lift = Math.max(0,f[j][2]-4) * 19;
      return Math.min(400, Math.hypot(v,lift));
    });
    return {feet:f.slice(1).map(p=>sub(p,f[0])), speed};
  });
}

function build(poses) {
  const all = {};
  const report = [];
  for (const [name, clip] of Object.entries(poses)) {
    const loop = name.includes('_Loop_');
    const info = features(clip,loop);
    const count = info.length-1;
    const keys = [
      info.map(f=>Math.round(f.speed[0])),
      info.map(f=>Math.round(f.speed[1])),
      info.map((_,i)=>loop ? 1 : Math.min(1,(count-i)*clip.length/count/0.18)),
    ];
    if (loop) {
      const stopName = name.replace('_Loop_', '_Stop_');
      const stop = poses[stopName];
      if (!stop) throw Error('找不到同方向的停步片段：'+stopName);
      const dest = features(stop,false);
      const limit = Math.min(Math.floor(0.48 / stop.length * (dest.length-1)),dest.length-1);
      // 同侧脚单独比较；让落地/摆动角色一致，再比较双踝和前掌的相对位置。
      const poseError = (a,b)=>a.feet.reduce((sum,p,k)=>sum+norm(sub(p,b.feet[k])),0)/4;
      const fits = info.map(f=>{
        let best = Infinity, index = 0;
        for (let i=0;i<=limit;i++) {
          const s=dest[i];
          const support = f.speed.reduce((sum,v,j)=>sum+Math.abs(Math.min(v,160)-Math.min(s.speed[j],160)),0);
          const cost = poseError(f,s) + support*0.07 + i*0.13;
          if (cost < best) { best=cost; index=i; }
        }
        return {phase:index/(dest.length-1), before:poseError(f,dest[0]), after:poseError(f,dest[index])};
      });
      const mean = k=>fits.reduce((s,f)=>s+f[k],0)/fits.length;
      report.push({name, meanFrameZeroCm:mean('before'), meanMatchedCm:mean('after')});
      keys.push(fits.map(x=>x.phase));
    }
    all[name] = {length:clip.length, keys};
  }
  return {all, report};
}

async function writeCurves(name, data) {
  return python(source + `
a = samples[${JSON.stringify(name)}]
values = ${JSON.stringify(data.keys)}
for curve, vals in zip(CURVES,values):
    times = [a.get_play_length()*i/(len(vals)-1) for i in range(len(vals))]
    lib.add_curve(a,curve,kind)
    lib.add_float_curve_keys(a,curve,times,vals)
    rt,rv = lib.get_float_keys(a,curve)
    if len(rt) != len(times) or any(abs(x-y)>0.001 for x,y in zip(vals,rv)):
        raise RuntimeError('曲线回读失败：' + curve)
if not u.EditorAssetLibrary.save_loaded_asset(a,only_if_is_dirty=False):
    raise RuntimeError('保存曲线失败')
say(True)
`);
}

const write = (method, graphName, args) => rpc(method,{assetPath:asset,graphName,deferCompile:true,...args});
const link = (g,from,out,to,input,replace=false) => write('connect_pins',g,{
  sourceNodeId:from,sourcePin:out,targetNodeId:to,targetPin:input,breakExistingTarget:replace,
});
const get = (g,nodeId,propertyName) => rpc('read_node_property',{assetPath:asset,graphName:g,nodeId,propertyName});
const pin = (n,p) => n.pins.find(x=>x.name===p);
const expectLink = (g,from,out,to,input) => {
  const edges = pin(g.nodes.find(n=>n.id===to),input)?.linkedTo;
  if (edges?.length!==1 || edges[0].nodeId!==from || edges[0].pin!==out)
    throw Error('接线回读失败：'+input);
};

async function verify(pre) {
  const anim = await read('AnimGraph');
  const run = await read('Run_Loop');
  const state = await read(machine);
  const nodes = anim.nodes.filter(n=>n.comment?.startsWith(marker));
  const slot = anim.nodes.find(n=>n.class==='AnimGraphNode_Slot' && n.title.includes('DefaultSlot'));
  const main = anim.nodes.find(n=>n.class==='AnimGraphNode_StateMachine' && n.title.startsWith(machine));
  const inertia = anim.nodes.find(n=>n.class==='AnimGraphNode_Inertialization');
  const find = title=>nodes.find(n=>n.comment===marker+title);
  const ordered = [find('进入组件空间'),find('左踝复制到 IK'),find('右踝复制到 IK'),
    find('双脚地面锁定'),find('解算左右腿'),find('回到局部空间')];
  if (ordered.some(n=>!n) || nodes.length!==6 || !slot || !main || !inertia) throw Error('缺少已装配节点。');
  expectLink(anim,main.id,'Pose',inertia.id,'Source');
  expectLink(anim,inertia.id,'Pose',ordered[0].id,'LocalPose');
  expectLink(anim,ordered[0].id,'ComponentPose',ordered[1].id,'ComponentPose');
  for(let i=1;i<5;i++) expectLink(anim,ordered[i].id,'Pose',ordered[i+1].id,'ComponentPose');
  expectLink(anim,ordered[5].id,'Pose',slot.id,'Source');
  const props = await get('AnimGraph',ordered[3].id,'Node.LegDefinitions');
  const ik = await get('AnimGraph',ordered[4].id,'Node.LegsDefinition');
  if (!props.value.includes('左足先EX') || !props.value.includes('右足先EX') ||
      !ik.value.includes('左足首D') || !ik.value.includes('右足首D')) throw Error('腿骨配置回读失败。');
  for (const id of [ordered[3].id,ordered[4].id]) {
    if ((await get('AnimGraph',id,'Node.AlphaCurveName')).value!==curves[2]) throw Error('IK 权重曲线回读失败。');
    if (pin(anim.nodes.find(n=>n.id===id),'AlphaCurveName')?.defaultValue!==curves[2])
      throw Error('IK 权重引脚默认值与配置不同。');
  }
  for (const [n,side,suffix] of [[ordered[1],'左','l'],[ordered[2],'右','r']]) {
    if ((await get('AnimGraph',n.id,'Node.SourceBone.BoneName')).value!==side+'足首D' ||
        (await get('AnimGraph',n.id,'Node.TargetBone.BoneName')).value!=='ik_foot_'+suffix)
      throw Error('IK 目标复制回读失败。');
    for (const property of ['bCopyTranslation','bCopyRotation']) {
      if ((await get('AnimGraph',n.id,'Node.'+property)).value!=='True' ||
          pin(n,property)?.defaultValue.toLowerCase()!=='true') throw Error('复制选项未生效。');
    }
  }
  const to = run.nodes.find(n=>n.class==='AnimGraphNode_BlendSpacePlayer');
  if (['X','Y'].some(axis => {
    const from = pin(to,axis)?.linkedTo?.[0];
    return !run.nodes.find(n=>n.id===from?.nodeId)?.comment?.startsWith(marker);
  })) throw Error('停步期间的移动采样坐标未锁存。');
  const runState = state.nodes.find(n=>n.class==='AnimStateNode' && n.title==='Run_Loop');
  const idleState = state.nodes.find(n=>n.class==='AnimStateNode' && n.title==='Idle');
  const bypass = state.nodes.some(n=>n.class==='AnimStateTransitionNode' &&
    pin(n,'In')?.linkedTo?.some(x=>x.nodeId===runState.id) &&
    pin(n,'Out')?.linkedTo?.some(x=>x.nodeId===idleState.id));
  if (bypass) throw Error('高速停步仍能跳过 Run_End。');
  const counts = Object.entries(pre.existing);
  if (!counts.length || counts.some(([n,c])=>c.length!==(n.includes('_Loop_')?4:3)))
    throw Error('至少有一条动画的 IK 曲线不完整。');
  return {nodes:nodes.map(n=>({id:n.id,comment:n.comment})), clips:counts.length, bypass};
}

async function main() {
  const pre = await inspect();
  if (process.argv.includes('--verify')) {
    console.log(JSON.stringify(await verify(pre),null,2));
    return;
  }
  const [anim,run,end,bypass,stop] = await Promise.all(
    ['AnimGraph','Run_Loop','Run_End','Run_Loop->Idle','Run_Loop->Run_End'].map(read));
  const count = Object.keys(pre.samples).length;
  if (pre.pie || pre.dirty.length) throw Error('需要停止 PIE 并保存目标蓝图及序列：'+JSON.stringify(pre.dirty));
  if (!count || Object.values(pre.existing).some(x=>x.length) ||
      [anim,run,end,bypass,stop].some(g=>g.hasMore) || anim.nodes.some(n=>n.comment?.startsWith(marker)) ||
      !bypass.transition || !stop.transition) throw Error('目标不符合首次装配条件，已有配置不会被覆盖。');
  const inertia = anim.nodes.find(n=>n.class==='AnimGraphNode_Inertialization');
  const slot = anim.nodes.find(n=>n.class==='AnimGraphNode_Slot' && n.title.includes('DefaultSlot'));
  const loopPlayer = run.nodes.find(n=>n.class==='AnimGraphNode_BlendSpacePlayer');
  expectLink(anim,inertia.id,'Pose',slot.id,'Source');
  const oldXY = ['X','Y'].map(p=>pin(loopPlayer,p).linkedTo[0]);
  const state = await read(machine);
  const endState = state.nodes.find(n=>n.class==='AnimStateNode' && n.title==='Run_End');
  const oldReset = (await get(machine,endState.id,'bAlwaysResetOnEntry')).value;
  const {all,report} = build(await sample());
  if (Object.keys(all).length!==count || report.length*2!==count) throw Error('采样没有覆盖全部循环与停步片段。');
  console.log(JSON.stringify({clips:count, matches:report},null,2));
  if (process.argv.includes('--preflight')) return;
  const backup = path.join(project,'Saved','UE_MCP_Bridge','yuno-stop-ik-'+Date.now());
  fs.mkdirSync(backup,{recursive:true});
  for (const p of [asset,...Object.values(pre.samples)]) {
    const relative = p.split('.')[0].replace('/Game/','Content/');
    for (const ext of ['.uasset','.uexp','.ubulk']) {
      const src=path.join(project,relative+ext), dst=path.join(backup,relative+ext);
      if (!fs.existsSync(src)) { if (ext==='.uasset') throw Error('找不到备份源：'+src); continue; }
      fs.mkdirSync(path.dirname(dst),{recursive:true});
      fs.copyFileSync(src,dst);
    }
  }
  fs.writeFileSync(path.join(backup,'before.json'),JSON.stringify({pre,anim,run,end,bypass,stop,report,oldReset},null,2));
  console.log('备份：'+backup);
  const added = [], baked = [];
  let removedBypass = false;
  const add = async (g,cls,comment,x,y,params={})=>{
    const n=await write('add_node',g,{nodeClass:cls,nodeParams:params,posX:x,posY:y});
    if (!n.nodeId) throw Error('节点创建失败：'+cls);
    added.push([g,n.nodeId]);
    if(comment) await set(g,n.nodeId,'NodeComment',marker+comment);
    return n.nodeId;
  };
  try {
    for (const [name,data] of Object.entries(all)) {
      baked.push(name);
      await writeCurves(name,data);
    }
    console.log('已烘焙并回读 '+baked.length+' 条动画的曲线。');
    const y=inertia.posY-300, x=inertia.posX;
    const toCS=await add('AnimGraph','AnimGraphNode_LocalToComponentSpace','进入组件空间',x+240,y);
    const left=await add('AnimGraph','AnimGraphNode_CopyBone','左踝复制到 IK',x+485,y);
    const right=await add('AnimGraph','AnimGraphNode_CopyBone','右踝复制到 IK',x+740,y);
    const plant=await add('AnimGraph','AnimGraphNode_FootPlacement','双脚地面锁定',x+1000,y);
    const leg=await add('AnimGraph','AnimGraphNode_LegIK','解算左右腿',x+1250,y);
    const toLS=await add('AnimGraph','AnimGraphNode_ComponentToLocalSpace','回到局部空间',x+1500,y);
    for (const [id,side,abbr] of [[left,'左','l'],[right,'右','r']]) {
      await set('AnimGraph',id,'Node.SourceBone.BoneName',side+'足首D');
      await set('AnimGraph',id,'Node.TargetBone.BoneName','ik_foot_'+abbr);
      await set('AnimGraph',id,'Node.ControlSpace','BCS_ComponentSpace');
      await set('AnimGraph',id,'bCopyTranslation',true);
      await set('AnimGraph',id,'bCopyRotation',true);
      await set('AnimGraph',id,'Node.bCopyTranslation',true);
      await set('AnimGraph',id,'Node.bCopyRotation',true);
    }
    const bone = name => '(BoneName="'+name+'")';
    const config = [['左','l','L'],['右','r','R']];
    const footDefs = config.map(([s,k,c]) =>
      '(FKFootBone='+bone(s+'足首D')+',IKFootBone='+bone('ik_foot_'+k)+',BallBone='+bone(s+'足先EX')+
      ',NumBonesInLimb=2,SpeedCurveName=Yuno_FootSpeed_'+c+')');
    const legDefs = config.map(([s,k]) => '(FKFootBone='+bone(s+'足首D')+',IKFootBone='+bone('ik_foot_'+k)+
      ',NumBonesInLimb=2,bEnableKneeTwistCorrection=False)');
    for (const [p,v] of Object.entries({
      'Node.PelvisBone.BoneName':'下半身','Node.IKFootRootBone.BoneName':'ik_foot_root',
      'Node.LegDefinitions':'('+footDefs.join(',')+')','Node.PlantSettings.SpeedThreshold':85,
      'Node.PlantSettings.UnalignmentSpeedThreshold':175,'Node.PlantSettings.DistanceToGround':7,
      'Node.PlantSettings.UnplantRadius':22,'Node.PelvisSettings.MaxOffset':7,
      'Node.PelvisSettings.HorizontalRebalancingWeight':0,
      'Node.TraceSettings.bDisableComplexTrace':true,'Node.TraceSettings.StartOffset':-25,
      'Node.TraceSettings.EndOffset':35,'Node.TraceSettings.SweepRadius':3,
    })) await set('AnimGraph',plant,p,v);
    await set('AnimGraph',leg,'Node.LegsDefinition','('+legDefs.join(',')+')');
    for (const id of [left,right,plant,leg]) {
      await set('AnimGraph',id,'Node.AlphaInputType','Curve');
      await set('AnimGraph',id,'Node.AlphaCurveName',curves[2]);
      await set('AnimGraph',id,'AlphaCurveName',curves[2]);
      await set('AnimGraph',id,'Node.LODThreshold',1);
    }
    // 复制使用完整目标；权重仅控制锁脚求解，避免混入辅助骨骼的静态参考位置。
    for (const id of [left,right,leg]) await set('AnimGraph',id,'Node.AlphaInputType','Float');
    await link('AnimGraph',inertia.id,'Pose',toCS,'LocalPose');
    await link('AnimGraph',toCS,'ComponentPose',left,'ComponentPose');
    await link('AnimGraph',left,'Pose',right,'ComponentPose');
    await link('AnimGraph',right,'Pose',plant,'ComponentPose');
    await link('AnimGraph',plant,'Pose',leg,'ComponentPose');
    await link('AnimGraph',leg,'Pose',toLS,'ComponentPose');
    await link('AnimGraph',toLS,'Pose',slot.id,'Source',true);
    const variable = (name,y) => add('Run_Loop','GetVar','读取 '+name,-950,y,{variableName:name});
    const moving = await variable('bShouldMove',160);
    for (const [i,p,name] of [[0,'X','StopGroundSpeed'],[1,'Y','StopLocomotionAngle']]) {
      const cache=await variable(name,300+i*180);
      const choose=await add('Run_Loop','CallFunction','松键时保持 '+p,-520,270+i*210,
        {functionName:'SelectFloat',targetClass:'/Script/Engine.KismetMathLibrary'});
      await link('Run_Loop',oldXY[i].nodeId,oldXY[i].pin,choose,'A');
      await link('Run_Loop',cache,name,choose,'B');
      await link('Run_Loop',moving,'bShouldMove',choose,'bPickA');
      await link('Run_Loop',choose,'ReturnValue',loopPlayer.id,p,true);
    }
    await set(machine,endState.id,'bAlwaysResetOnEntry',true);
    const bakedRead=await inspect();
    if (Object.entries(bakedRead.existing).some(([n,c])=>c.length!==(n.includes('_Loop_')?4:3)))
      throw Error('曲线不完整，保留原高速停步路径。');
    await write('delete_node',machine,{nodeId:bypass.transition.transitionGuid});
    removedBypass = true;
    const result = await verify(await inspect());
    fs.writeFileSync(path.join(backup,'after.json'),JSON.stringify(result,null,2));
    console.log(JSON.stringify(result,null,2));
  } catch(error) {
    // 保留所有二进制原件和装配记录，失败时不以磁盘文件覆盖已打开的编辑器对象。
    fs.writeFileSync(path.join(backup,'failure.json'),JSON.stringify({error:String(error),added,baked,removedBypass},null,2));
    throw Error(error.message+'\n备份与部分写入记录：'+backup);
  }
}

main().catch(error=>{console.error(error.message);process.exitCode=1;});
