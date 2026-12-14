"""Hand-rolled discrete event loop (no external dependencies)."""
import heapq


class EventLoop:
    def __init__(self):
        self._heap = []
        self._seq = 0
        self.now = 0.0

    def schedule(self, delay, callback, prio=0):
        """Schedule callback at now + delay. Ties break FIFO via seq."""
        heapq.heappush(self._heap, (self.now + max(0.0, delay), self._seq, prio, callback))
        self._seq += 1

    def run(self, until):
        """Process events until time `until`; later events are dropped (round over)."""
        while self._heap:
            t, _, _, cb = self._heap[0]
            if t > until:
                break
            heapq.heappop(self._heap)
            self.now = t
            cb()
        self.now = until
        self._heap.clear()
