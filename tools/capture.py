"""Bounded, silent recording of guest frames only."""
import io
import time

from PIL import Image, ImageOps


class Clip:
    def __init__(self):
        self.frames = []
        self.times = []
        self.size = None

    def sample(self, data):
        now = time.monotonic()
        if self.times and now-self.times[-1] < .2:
            return False
        with Image.open(io.BytesIO(data)) as frame:
            if self.size is None:
                frame.thumbnail((800, 600))
                self.size = frame.size
            self.frames.append(ImageOps.pad(frame, self.size, color="#061122"))
        self.times.append(now)
        return len(self.frames) >= 75 or now-self.times[0] >= 15

    def save(self, folder):
        folder.mkdir(exist_ok=True)
        dest = folder / f"Atak-A2-{time.time_ns()}.webp"
        ends = self.times[1:] + [time.monotonic()]
        durations = [max(100, round(1000*(end-start))) for start, end in zip(self.times, ends)]
        self.frames[0].save(dest, save_all=True, append_images=self.frames[1:], method=1,
                            duration=durations, quality=88, loop=0)
        return dest
