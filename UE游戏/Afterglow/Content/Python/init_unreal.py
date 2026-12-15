import unreal
import workshop_runtime

workshop_tick = unreal.register_slate_post_tick_callback(workshop_runtime.tick)
