"""Execute from the UE Python console while PIE is running."""
import unreal as u
import afterglow_runtime as r
from pathlib import Path
import json

s=r._session
assert s is not None, 'Start PIE first'
results=[]
def check(condition, message):
    assert condition,message
    results.append(message)

s.tick(.016,{'R'}); s.tick(.016,set())
check(s.orientation==[1,0,0,1],'Reset restores initial mirrors')
p=s.actors['Robot'].get_actor_location()
s.tick(.05,{'D'})
check(s.actors['Robot'].get_actor_location().x<p.x,'D moves right in fixed camera view')
s.tick(.016,set())
s.tick(.016,{'SpaceBar'}); s.tick(.016,set())
check(not s.success and s.shots==1,'Initial mirror setup fails without ending game')
for _ in range(100): s.tick(.05,set())
check(not s.open,'Failed beam leaves door locked')
# Approach M1; the ordinary E action must rotate the nearest mirror.
s.actors['Robot'].set_actor_location(u.Vector(-230,-400,45),False,False)
s.tick(.016,{'E'}); s.tick(.016,set())
check(s.orientation[0]==0,'E rotates a nearby mirror')
s.actors['Robot'].set_actor_location(u.Vector(230,300,45),False,False)
s.tick(.016,{'E'}); s.tick(.016,set())
check(s.orientation==[0,0,1,1],'Second interaction creates the unique solution')
s.tick(.016,{'SpaceBar'}); s.tick(.016,set())
for _ in range(100): s.tick(.05,set())
check(s.success and s.open,'Solved shot powers receiver and opens exit')
check(s.events[-1]==('receiver',2),'Receiver receives exactly 2 energy')
check(s.actors['ExitDoor'].get_actor_location().z<0,'Door mesh physically retracts')
s.actors['Robot'].set_actor_location(u.Vector(710,480,45),False,False)
s.tick(.016,set())
check(s.won,'Entering open exit completes room')
s.tick(.016,{'R'}); s.tick(.016,set())
check(not s.won and not s.open and s.shots==0,'Replay resets completed room')
Path(u.Paths.project_dir()+'validation.json').write_text(json.dumps({'passed':results},indent=2),encoding='utf-8')
u.log('AFTERGLOW_VALIDATION_PASSED '+str(len(results)))
