import asyncio
from pathlib import Path
import socket
import tempfile
import unittest
from unittest.mock import patch
from uuid import uuid4

from test_player_identity import seed
import lan_admission as lan


class HostWaits:
    """Stands in for `lan.asyncio`: the test, not the clock, ends each host pause and receipt deadline."""

    def __init__(self):
        self.parked = asyncio.Queue()

    def __getattr__(self, name):
        return getattr(asyncio, name)

    def park(self, delay):
        end = asyncio.get_running_loop().create_future()
        self.parked.put_nowait((delay, end))
        return end

    async def sleep(self, delay):
        await self.park(delay)

    async def wait_for(self, awaitable, timeout):
        # The relay's only wait on an Event is the wait for a commit receipt.
        if getattr(awaitable, "__qualname__", "") != "Event.wait":
            return await asyncio.wait_for(awaitable, timeout)
        received = asyncio.ensure_future(awaitable)
        await asyncio.wait({received, self.park(timeout)}, return_when=asyncio.FIRST_COMPLETED)
        if received.done():
            return received.result()
        received.cancel()
        raise TimeoutError

    async def reached(self):
        # The limit only turns a hang into a failure.
        return await asyncio.wait_for(self.parked.get(), 60)


class AdmissionChecks(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        fixture = tempfile.TemporaryDirectory()
        self.addCleanup(fixture.cleanup)
        self.root = Path(fixture.name)
        seed(self.root)
        self.profile, self.character = uuid4(), uuid4()
        self.key, self.sha = b"k" * 32, b"s" * 32
        self.claim = self.profile.bytes + self.character.bytes + self.sha
        lan.credential(self.root, str(self.profile), self.key)
        lan.authorize(self.root, str(self.profile), str(self.character), self.sha)
        self.handoff = []
        self.accepted = []
        stub = patch.object(lan, "ipc", side_effect=lambda *args: self.handoff.append(args))
        stub.start()
        self.addCleanup(stub.stop)
        self.backend = await asyncio.start_server(self.echo, lan.LOOPBACK, 0, family=socket.AF_INET)
        game_port = self.backend.sockets[0].getsockname()[1]
        self.host = lan.Host(self.root, "test", game_port)
        self.listener = await asyncio.start_server(self.host.accept, lan.LOOPBACK, 0, family=socket.AF_INET)
        self.port = self.listener.sockets[0].getsockname()[1]
        self.addAsyncCleanup(self.shutdown)

    async def shutdown(self):
        for listener in (self.listener, self.backend):
            listener.close()
            await listener.wait_closed()
        for _ in range(100):
            if self.host.active == 0:
                break
            await asyncio.sleep(0.01)

    async def echo(self, reader, writer):
        self.accepted.append(writer.get_extra_info("peername")[1])
        try:
            while chunk := await reader.read(1024):
                writer.write(chunk)
                await writer.drain()
        finally:
            await lan.close(writer)

    async def connect(self, claim=None, key=None, replay=None):
        reader, writer = await asyncio.open_connection(lan.LOOPBACK, self.port)
        self.addAsyncCleanup(lan.close, writer)
        nonce = await lan.read(reader, 32)
        claim = claim or self.claim
        supplied = replay or lan.proof(key or self.key, nonce, claim)
        writer.write(claim + supplied)
        await writer.drain()
        return reader, writer, await lan.read(reader, 1), supplied

    async def test_wrong_credentials_cross_profile_snapshot_and_replay(self):
        self.assertEqual((await self.connect(key=b"x" * 32))[2], b"\x00")
        self.assertEqual((await self.connect(claim=uuid4().bytes + self.claim[16:]))[2], b"\x00")
        self.assertEqual((await self.connect(claim=self.claim[:32] + bytes(32)))[2], b"\x00")
        self.assertFalse(self.handoff)
        reader, writer, verdict, proof = await self.connect()
        self.assertEqual(verdict, b"\x01")
        self.assertEqual((await self.connect(replay=proof))[2], b"\x00")
        self.assertEqual(self.handoff[0][2], self.accepted[0])
        await lan.write_frame(writer, lan.NATIVE_FRAME, b"native")
        self.assertEqual(lan.RELAY_FRAME.unpack(await lan.read(reader, lan.RELAY_FRAME.size)),
                         (lan.NATIVE_FRAME, 6))
        self.assertEqual(await lan.read(reader, 6), b"native")

    async def test_rotation_and_revocation_disconnect_existing_streams(self):
        first, _, first_verdict, _ = await self.connect()
        self.assertEqual(first_verdict, b"\x01")
        lan.credential(self.root, str(self.profile), b"n" * 32)
        self.assertEqual(await asyncio.wait_for(first.read(), 4), b"")
        self.assertEqual((await self.connect())[2], b"\x00")
        second, _, second_verdict, _ = await self.connect(key=b"n" * 32)
        self.assertEqual(second_verdict, b"\x01")
        lan.credential(self.root, str(self.profile), None)
        self.assertEqual(await asyncio.wait_for(second.read(), 4), b"")
        self.assertEqual((await self.connect(key=b"n" * 32))[2], b"\x00")

    async def test_progress_waits_for_native_admission_and_retries_until_receipt(self):
        snapshot = lan.lan_progress.ROW.pack(uuid4().bytes, 1, 1)
        ready = False
        polls = []
        waits = HostWaits()

        def ipc(_pipe, action, *_):
            if action == 3:
                polls.append(ready)
            return action != 3 or ready

        async def frame(reader):
            kind, size = lan.RELAY_FRAME.unpack(await lan.read(reader, lan.RELAY_FRAME.size))
            return kind, await lan.read(reader, size)

        async def idle(_host, *_):
            # The credential watcher also sleeps; only the progress loop is driven here.
            await asyncio.Event().wait()

        with patch.object(lan, "ipc", side_effect=ipc), patch.object(lan, "asyncio", waits), patch.object(
            lan, "TIMEOUT", 60
        ), patch.object(lan.Host, "watch", idle), patch.object(
            lan.lan_progress, "snapshots", side_effect=lambda _root, _claim, after, **_features: (1 if not after else after,
                                                                                    snapshot if not after else b""),
        ) as feed:
            reader, writer, verdict, _ = await self.connect()
            self.assertEqual(verdict, b"\x01")

            async def host_reaches(expected):
                delay, end = await waits.reached()
                self.assertEqual(delay, expected)
                return end

            pause, receipt = 1, lan.TIMEOUT
            (await host_reaches(pause)).set_result(None)
            end = await host_reaches(pause)
            self.assertEqual(polls, [False])
            feed.assert_not_called()

            ready = True
            end.set_result(None)
            deadline = await host_reaches(receipt)
            update = (lan.PROGRESS_FRAME, lan.CURSOR.pack(1) + snapshot)
            self.assertEqual(await frame(reader), update)
            await lan.write_frame(writer, lan.NATIVE_FRAME, b"still playing")
            self.assertEqual(await frame(reader), (lan.NATIVE_FRAME, b"still playing"))

            # No receipt: the deadline passes and the same batch is sent again.
            deadline.set_result(None)
            (await host_reaches(pause)).set_result(None)
            await host_reaches(receipt)
            self.assertEqual(feed.call_args.args[-1], 0)
            self.assertEqual(await frame(reader), update)

            await lan.write_frame(writer, lan.ACK_FRAME, lan.CURSOR.pack(1))
            (await host_reaches(pause)).set_result(None)
            await host_reaches(pause)
            self.assertEqual(feed.call_count, 3)
            self.assertEqual(feed.call_args.args[-1], 1)
            self.assertEqual(feed.call_args.kwargs, {'playtime': False, 'combat': False})

    async def test_two_active_sockets_have_distinct_handoffs(self):
        left, right = await asyncio.gather(self.connect(), self.connect())
        self.assertEqual(left[2], b"\x01")
        self.assertEqual(right[2], b"\x01")
        self.assertEqual(len(set(self.accepted)), 2)
        self.assertEqual(set(self.accepted), {call[2] for call in self.handoff})
        self.assertNotEqual(self.handoff[0][4], self.handoff[1][4])


if __name__ == "__main__":
    unittest.main()
