"""Synthesize and import the workshop's original instrument sounds."""
import math
from pathlib import Path
import struct
import wave

import unreal as u

FOLDER = '/Game/WorkshopAudio'
RATE = 24000
# Start, duration, initial and final frequency, amplitude.
SOUNDS = {
    'Latch': [(0., .048, 720, 160, .32), (.048, .074, 240, 104, .24)],
    'Mirror': [(0., .09, 390, 160, .25), (.07, .055, 880, 330, .17)],
    'Pulse': [(0., .14, 760, 286, .33), (.03, .13, 340, 150, .17)],
    'Bounce': [(0., .12, 660, 498, .19)],
    'Crystal': [(0., .22, 430, 540, .26), (.065, .25, 650, 780, .23),
                (.135, .28, 960, 1080, .17)],
    'Door': [(0., .57, 113, 75, .28), (.15, .47, 330, 330, .18),
             (.24, .52, 440, 440, .19), (.36, .70, 660, 660, .15)],
}


def write_wave(path, notes):
    length = max(start + duration for start, duration, *_ in notes)
    samples = [0.] * math.ceil(length * RATE)
    for start, duration, initial, final, amplitude in notes:
        offset = round(start * RATE)
        for frame in range(min(round(duration * RATE), len(samples) - offset)):
            time = frame / RATE
            phase = math.tau * (initial * time + (final - initial) * time ** 2 / (2 * duration))
            envelope = min(1., time / .008) * (1. - time / duration) ** 2
            samples[frame + offset] += amplitude * envelope * (math.sin(phase) + .17 * math.sin(2 * phase))
    with wave.open(str(path), 'wb') as stream:
        stream.setparams((1, 2, RATE, 0, 'NONE', 'not compressed'))
        stream.writeframes(struct.pack(f'<{len(samples)}h', *(round(value * 32767) for value in samples)))


def build_sounds():
    scratch = Path(u.Paths.project_saved_dir()).resolve() / 'WorkshopAudioBuild'
    scratch.mkdir(parents=True, exist_ok=True)
    tasks = []
    for name, notes in SOUNDS.items():
        if u.EditorAssetLibrary.does_asset_exist(f'{FOLDER}/{name}'):
            continue
        source = scratch / f'{name}.wav'
        write_wave(source, notes)
        task = u.AssetImportTask()
        for prop, value in {'filename': str(source), 'destination_path': FOLDER,
                            'automated': True, 'save': True}.items():
            task.set_editor_property(prop, value)
        tasks.append(task)
    if tasks:
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
        for task in tasks:
            assert task.get_editor_property('imported_object_paths'), task.get_editor_property('filename')
