"""Timed, one-shot story beats rendered by a UMG TextBlock."""
from collections import deque

import unreal as u

WIDGET_ASSET = '/Game/UI/WBP_GPTMonologue'
WIDGET_CLASS = WIDGET_ASSET + '.WBP_GPTMonologue_C'
TEXT_NAME = 'MonologueText'
LINES = {
    'wake': ('主人的实验室。我应该是这里最后一个“人”了。', 5.5),
    'log': ('值班记录的最后一行只有半句话。这是人类最后的痕迹吗？', 5.),
    'box': ('黄光里，一件件东西凭空成形。\nClaude 把这种现象写进过报告。我以为那只是个假设。', 5.),
    'claude': ('四台电视同时亮了。那些螃蟹是从屏幕里出来的。\n我认得它们的信号。Claude，人类的毁灭者。', 5.5),
    'crystal': ('115 号样本。档案里的蓝光和它一模一样。据说蕴含着丰富的能量。', 5.),
    'socket': ('插槽摸起来还有一点温度。\n上一个把晶体放在这里的人，走出去了吗？', 4.5),
    'exit': ('走廊里的灯亮了。\n我该出去吗？出去又有什么意义？', 5.5),
}


class Monologue:
    @classmethod
    def from_viewport(cls, world, controller):
        widget_class = u.load_class(None, WIDGET_CLASS)
        if not widget_class:
            return None
        # Create Widget is reflected but is hidden from the regular Python API.
        library = u.get_default_object(u.WidgetLibrary)
        widget = library.call_method('Create', args=(world, widget_class, controller))
        text = next((block for block in u.ObjectIterator(u.TextBlock)
                     if block.get_name() == TEXT_NAME and block.get_typed_outer(u.UserWidget) == widget), None)
        if text is None:
            raise RuntimeError('The story widget is missing its UMG MonologueText block.')
        widget.add_to_viewport(20)
        return cls(widget, text)

    def __init__(self, widget, text):
        self.widget, self.text = widget, text
        self.pending = deque()
        self.seen = set()
        self.reset()

    def reset(self):
        self.pending.clear()
        self.seen.clear()
        self.widget.set_visibility(u.SlateVisibility.COLLAPSED)
        self.time = .65
        self.visible = False
        self.enqueue('wake')

    def enqueue(self, beat):
        if beat not in self.seen:
            self.seen.add(beat)
            self.pending.append(beat)

    def conclude(self):
        self.pending.clear()
        self.time = min(self.time, 1.2)
        self.enqueue('exit')

    def update(self, dt):
        self.time -= dt
        if self.time > 0.:
            return
        if self.visible:
            self.widget.set_visibility(u.SlateVisibility.COLLAPSED)
            self.visible = False
            self.time = .32
        elif self.pending:
            line, self.time = LINES[self.pending.popleft()]
            self.text.set_text(line)
            self.widget.set_visibility(u.SlateVisibility.HIT_TEST_INVISIBLE)
            self.visible = True
