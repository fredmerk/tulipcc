# SPDX-License-Identifier: MIT
"""Sequential specification model; no native threads, ISR or scheduler proof."""
from collections import deque
from itertools import product
import unittest


class Protocol:
    def __init__(self, capacity=3, drop_oldest=False):
        if capacity <= 0:
            raise ValueError('capacity')
        self.capacity = capacity
        self.drop_oldest = drop_oldest
        self.queue = deque()
        self.pending = False
        self.received = self.invalid = self.dropped = self.delivered = 0
        self.attempts = self.rejected = self.coalesced = 0
        self.high_water = 0

    def offer(self, message, accepts):
        self.received += 1
        if not 1 <= len(message) <= 3:
            self.invalid += 1
            return
        if len(self.queue) == self.capacity:
            self.dropped += 1
            if not self.drop_oldest:
                self.retry(accepts)
                return
            self.queue.popleft()
        self.queue.append(bytes(message))
        self.high_water = max(self.high_water, len(self.queue))
        self.retry(accepts)

    def retry(self, accepts):
        # A safe independent service must call this even without new arrivals.
        if not self.queue:
            return
        if self.pending:
            self.coalesced += 1
            return
        self.attempts += 1
        if accepts:
            self.pending = True
        else:
            self.rejected += 1

    def drain(self, budget, accepts):
        if not self.pending or budget <= 0:
            raise ValueError('notification or budget')
        batch = []
        while self.queue and len(batch) < budget:
            batch.append(self.queue.popleft())
        self.delivered += len(batch)
        # Abstract atomic release/recheck transition; real implementation must
        # prove this against producer races and scheduler execution contexts.
        self.pending = False
        self.retry(accepts)
        return batch

    def check(self):
        assert len(self.queue) <= self.capacity
        assert self.high_water <= self.capacity
        assert self.received == self.invalid + self.dropped + self.delivered + len(self.queue)
        assert self.rejected <= self.attempts


class ProtocolTests(unittest.TestCase):
    def test_retry_without_new_arrival(self):
        q = Protocol()
        q.offer(b'a', False)
        self.assertFalse(q.pending)
        q.retry(True)
        self.assertEqual(q.drain(1, True), [b'a'])
        self.assertFalse(q.pending)
        q.check()

    def test_bounded_drain_and_failed_reschedule(self):
        q = Protocol()
        for message in (b'a', b'b', b'c'):
            q.offer(message, True)
        self.assertEqual(q.attempts, 1)
        self.assertEqual(q.drain(1, False), [b'a'])
        self.assertFalse(q.pending)
        q.retry(True)
        self.assertEqual(q.drain(2, True), [b'b', b'c'])
        q.check()

    def test_both_overflow_policies(self):
        for policy, expected in [(False, [b'a', b'b']), (True, [b'b', b'c'])]:
            q = Protocol(2, policy)
            for message in (b'a', b'b', b'c'):
                q.offer(message, True)
            self.assertEqual(q.drain(2, True), expected)
            self.assertEqual(q.dropped, 1)
            q.check()

    def test_invalid_length(self):
        q = Protocol()
        q.offer(b'', True)
        q.offer(b'abcd', True)
        self.assertEqual(q.invalid, 2)
        self.assertEqual(q.attempts, 0)
        q.check()

    def test_source_buffer_copy(self):
        q = Protocol()
        source = bytearray(b'abc')
        q.offer(source, True)
        source[0] = 0
        self.assertEqual(q.drain(1, True), [b'abc'])
        q.check()

    def test_bounded_transition_sequences(self):
        # Exhaustive short serial sequences, not concurrent interleavings.
        for policy in (False, True):
            for actions in product(range(5), repeat=5):
                q = Protocol(2, policy)
                for i, action in enumerate(actions):
                    if action < 2:
                        q.offer(bytes([i]), bool(action))
                    elif action < 4:
                        q.retry(bool(action % 2))
                    elif q.pending:
                        q.drain(1, False)
                    q.check()
                while q.queue:
                    q.retry(True)
                    q.drain(2, True)
                q.check()


if __name__ == '__main__':
    unittest.main()
