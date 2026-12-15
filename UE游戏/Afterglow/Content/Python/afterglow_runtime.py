"""Editor-only PIE prototype driver. Not used by packaged games."""
import unreal as u
import math
import traceback
from afterglow_rules import MIRRORS, INITIAL, SOLUTION, trace

V=u.Vector
_handle=None
_session=None
_last_error=None

class Session:
    def __init__(self,world):
        self.world=world
        self.pc=u.GameplayStatics.get_player_controller(world,0)
        self.actors={a.get_actor_label():a for a in u.GameplayStatics.get_all_actors_of_class(world,u.Actor)}
        self.orientation=list(INITIAL)
        self.previous=set()
        self.path=[]
        self.elapsed=0.
        self.open=False
        self.won=False
        self.shots=0
        self.key_objects={}
        for name in ('W','A','S','D','E','SpaceBar','R','H'):
            key=u.Key()
            key.set_editor_property('key_name',name)
            self.key_objects[name]=key
        self.pc.set_view_target_with_blend(self.actors['LabCamera'],0.)
        pawn=self.pc.get_controlled_pawn()
        if pawn:
            pawn.set_actor_hidden_in_game(True)
            pawn.set_actor_enable_collision(False)
        self.pc.set_editor_property('show_mouse_cursor',False)
        self.message('靠近反射镜，按 E 旋转。让最后一束光抵达接收器。')
        u.log('AFTERGLOW_PIE_READY')

    def text(self,label,value):
        self.actors[label].text_render.set_text(value)

    def message(self,value):
        self.text('Status',value)

    def rotate(self,i):
        self.orientation[i]=1-self.orientation[i]
        self.actors['Mirror_%d'%i].set_actor_rotation(u.Rotator(0,45+90*self.orientation[i],0),False)
        marker=self.actors.get('MirrorDirection_%d'%i)
        if marker: marker.set_actor_rotation(u.Rotator(0,45+90*self.orientation[i],0),False)
        self.path=[]
        self.message('反射镜 %d 已旋转 90°，按空格测试光路。'%(i+1))

    def fire(self):
        self.shots+=1
        self.path,self.events,self.success=trace(self.orientation)
        self.elapsed=0.
        self.message('光束已发射。每次反射消耗 1 点能量。')
        self.text('HUD','能量 4 / 4    ·    第 %d 次发射'%self.shots)
        u.log('AFTERGLOW_SHOT '+str(self.orientation)+' '+str(self.events))

    def tick(self,dt, test_keys=None):
        dt=min(dt,.05)
        keys=set(test_keys) if test_keys is not None else {k for k,key in self.key_objects.items() if self.pc.is_input_key_down(key) or self.pc.was_input_key_just_pressed(key)}
        pressed=keys-self.previous
        self.previous=keys
        robot=self.actors['Robot']
        p=robot.get_actor_location()
        if not self.won:
            dx=float('A' in keys)-float('D' in keys)
            dy=float('W' in keys)-float('S' in keys)
            length=math.hypot(dx,dy)
            if length:
                x=max(-795,min(795,p.x+dx/length*320*dt))
                y=max(-545,min(565,p.y+dy/length*320*dt))
                obstacles=list(MIRRORS)+[(0,300),(-730,-400),(730,-200)]
                if all(math.hypot(x-ox,y-oy)>74 for ox,oy in obstacles):
                    p=V(x,y,45)
                    robot.set_actor_location(p,False,False)
                    self.actors['RobotEye'].set_actor_location(V(x,y-28,65),False,False)
            near=min(range(4),key=lambda i: math.hypot(p.x-MIRRORS[i][0],p.y-MIRRORS[i][1]))
            distance=math.hypot(p.x-MIRRORS[near][0],p.y-MIRRORS[near][1])
            for i in range(4):
                self.text('MirrorLabel_%d'%i,'反射镜 %d%s'%(i+1,'  [E 旋转]' if near==i and distance<185 else ''))
            if 'E' in pressed:
                if distance<185: self.rotate(near)
                else: self.message('距离太远，请靠近反射镜后按 E。')
            if 'SpaceBar' in pressed: self.fire()
            if 'H' in pressed:
                self.message('提示：先反射两次，再穿过晶体。初始状态只需旋转 1 号和 3 号镜。')
            if self.open and p.x>600 and p.y>430:
                self.won=True
                self.message('实验室重获光明。你守住了最后一束光。按 R 再玩一次。')
                self.text('HUD','关卡完成    ·    发射 %d 次    ·    剩余能量 2'%self.shots)
                u.log('AFTERGLOW_ROOM_COMPLETE')
        if 'R' in pressed:
            self.orientation=list(INITIAL)
            for i,o in enumerate(self.orientation):
                self.actors['Mirror_%d'%i].set_actor_rotation(u.Rotator(0,45+90*o,0),False)
                marker=self.actors.get('MirrorDirection_%d'%i)
                if marker: marker.set_actor_rotation(u.Rotator(0,45+90*o,0),False)
            self.path=[]; self.open=False; self.won=False; self.shots=0
            self.actors['ExitDoor'].set_actor_location(V(710,535,95),False,False)
            robot.set_actor_location(V(0,-430,45),False,False)
            self.actors['RobotEye'].set_actor_location(V(0,-458,65),False,False)
            self.text('ExitLabel','出口 · 未通电')
            self.text('HUD','能量 4 / 4    ·    接收器未点亮')
            self.message('房间已重置。每次发射都会恢复 4 点能量。')
        if self.path:
            self.elapsed+=dt
            count=min(len(self.path),int(self.elapsed/.5)+1)
            for a,b,e in self.path[:count]:
                color=u.LinearColor(.06,.7,1,1) if e>=3 else u.LinearColor(1,.45,.04,1)
                u.SystemLibrary.draw_debug_line(self.world,V(a[0],a[1],105),V(b[0],b[1],105),color,.075,5.)
            if self.elapsed < len(self.path)*.5:
                current=self.path[count-1][2]
                self.text('HUD','光束能量 %d / 4    ·    第 %d 次发射'%(current,self.shots))
            elif not self.won:
                end=self.events[-1]
                if self.success:
                    if not self.open: u.log('AFTERGLOW_DOOR_OPEN energy=2')
                    self.open=True
                    self.actors['ExitDoor'].set_actor_location(V(710,535,-160),False,False)
                    self.text('ExitLabel','出口 · 已开启')
                    self.text('HUD','接收器已点亮    ·    剩余能量 %d / 4'%end[1])
                    self.message('光路接通！保留 2 点能量。请前往左上方出口。')
                else:
                    self.text('HUD','接收器未点亮    ·    能量已恢复 4 / 4')
                    self.message('光束能量耗尽，请调整镜面。' if end[1]<=0 else '光束未抵达接收器，调整镜面后可再次发射。')

def tick(dt):
    global _session,_last_error
    try:
        world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()
        if not world:
            _session=None
            return
        if _session is None or _session.world!=world:
            pc=u.GameplayStatics.get_player_controller(world,0)
            if not pc: return
            _session=Session(world)
        _session.tick(dt)
    except Exception:
        error=traceback.format_exc()
        if error!=_last_error:
            u.log_error(error); _last_error=error

def install():
    global _handle
    if _handle is not None:
        u.unregister_slate_post_tick_callback(_handle)
    _handle=u.register_slate_post_tick_callback(tick)
    u.log('AFTERGLOW_DRIVER_INSTALLED - Press Play in the editor.')
