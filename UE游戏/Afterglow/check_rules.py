import sys
from pathlib import Path
from itertools import product
sys.path.insert(0,str(Path(__file__).parent/'Content'/'Python'))
from afterglow_rules import *

segments,events,success=trace(SOLUTION)
assert success and events==[('M1',3),('M2',2),('crystal',4),('M3',3),('M4',2),('receiver',2)],events
assert not trace(INITIAL)[2]
empty_segments, empty_events, empty_success = trace(SOLUTION, crystal_enabled=False)
assert not empty_success
assert len(empty_segments) == len(empty_events)
assert all(event != 'crystal' for event, _ in empty_events)
solutions=[list(o) for o in product((0,1),repeat=4) if trace(o)[2]]
assert solutions==[SOLUTION],solutions
assert trace(SOLUTION)==trace(SOLUTION), 'Each shot must reset crystal and energy'
print('PASS: all 16 mirror configurations; unique solution; exact energy sequence; crystal required; repeatable shots.')
