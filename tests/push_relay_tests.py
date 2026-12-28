"""Run with python -B tests/push_relay_tests.py after installing aiohttp."""

import asyncio
import sys
import unittest
from pathlib import Path

from aiohttp.test_utils import AioHTTPTestCase

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
from push_relay import create_app


class PushRelayTests(AioHTTPTestCase):
    async def get_application(self):
        return create_app("测试", "确认")

    async def login(self, device, code="确认", expected=True, activity=False):
        ws = await self.client.ws_connect("/ws")
        self.addAsyncCleanup(ws.close)
        await ws.send_json(dict(messageType=5, serial=1, toDevice=device, toUser="测试", data=code,
                                supportsActivity=activity))
        answer = await ws.receive_json(timeout=2)
        self.assertEqual((answer["messageType"], answer["replyTo"]), (6, 1))
        self.assertIs(answer["isSuccess"], expected)
        if not expected:
            await ws.close()
            return answer
        if activity:
            self.assertIs(answer["active"], True)
        return ws

    async def post(self, status=200, **options):
        body = dict(toUser="测试", code="确认", data="文字 ✓")
        body.update(options)
        async with self.client.post("/to/quicker", json=body) as response:
            self.assertEqual(response.status, status)
            if status == 200:
                self.assertEqual(response.headers["Cache-Control"], "no-store")
                if options.get("txt"):
                    self.assertEqual(response.content_type, "text/plain")
                    return await response.text()
                return await response.json()

    async def route(self, name, deliveries):
        task = asyncio.create_task(self.post(toDevice=name))
        expected = {}
        for key, ws, success in deliveries:
            packet = await ws.receive_json(timeout=2)
            self.assertEqual(packet["operation"], "copy")
            self.assertEqual(packet["data"], "文字 ✓")
            self.assertEqual(packet["messageType"], 2)
            await ws.send_json(dict(messageType=4, replyTo=packet["serial"], isSuccess=success))
            expected[key] = success
        result = await task
        self.assertEqual(result["devices"], expected)
        self.assertEqual(result["successCount"], sum(expected.values()))
        self.assertEqual(result["isSuccess"], any(expected.values()))
        self.assertEqual(result["outcomes"], {key: "ok" if ok else "rejected" for key, ok in expected.items()})
        self.assertGreaterEqual(result["timeCost"], 0)
        self.assertEqual(result["errorMessage"] is None, bool(expected) and all(expected.values()))

    async def test_form_and_authentication(self):
        async with self.client.get("/") as page:
            self.assertIn("发送到剪贴板", await page.text())
            self.assertEqual(page.headers["Cache-Control"], "no-store")
        await self.login("one", "wrong", False)
        await self.login("*", expected=False)
        await self.post(401, code="wrong")
        await self.post(401, toUser="other")
        await self.post(400, data="")
        await self.post(400, data="a\x00b")
        await self.post(400, operation="other")
        await self.post(400, toDevice="!")
        await self.post(400, maxWaitMs=True)
        await self.post(413, data="x" * 30720)
        await self.route("", [])

    async def test_routing_and_duplicate_names(self):
        one = await self.login("one")
        two = await self.login("two")
        duplicate = await self.login("one", expected=False)
        self.assertEqual(duplicate["reason"], "deviceInUse")
        await self.route("", [("two", two, True)])
        await self.route("one", [("one", one, True)])
        await self.route("*", [("one", one, False), ("two", two, True)])
        await self.route("!two", [("one", one, True)])
        await self.route("missing", [])
        await two.close()
        await self.route("", [("one", one, True)])
        replacement = await self.login("two")
        await self.route("", [("two", replacement, True)])

    async def test_device_list_and_activity_changes(self):
        async def check_list(*names):
            async with self.client.post("/get/devices", json={"toUser": "测试", "code": "确认"}) as response:
                self.assertEqual(response.status, 200)
                self.assertEqual(response.headers["Cache-Control"], "no-store")
                self.assertEqual(await response.json(), dict(devices=list(names), count=len(names),
                                                             activeDevice=names[0] if names else ""))

        async def check_state(peer, active):
            self.assertEqual(await peer.receive_json(timeout=2), dict(messageType=7, active=active))

        async with self.client.post("/get/devices", json={"toUser": "测试", "code": "bad"}) as response:
            self.assertEqual(response.status, 401)
        await check_list()
        one = await self.login("one", activity=True)
        two = await self.login("two", activity=True)
        await check_state(one, False)
        await check_list("two", "one")
        await self.route("", [("two", two, True)])
        await one.send_json({"messageType": 8, "operation": "activate", "toDevice": "two"})
        await check_state(two, False)
        await check_state(one, True)
        await check_list("one", "two")
        await self.route("", [("one", one, True)])
        await self.route("two", [("two", two, True)])
        await self.route("!one", [("two", two, True)])
        legacy = await self.login("old")
        await check_state(one, False)
        await self.route("", [("old", legacy, True)])
        await legacy.close()
        await check_state(one, True)
        await one.close()
        await check_state(two, True)
        await check_list("two")
        await self.route("", [("two", two, True)])
        await two.close()
        await check_list()

    async def test_outcomes_and_text_response(self):
        await self.post(400, txt="true")
        self.assertTrue((await self.post(txt=True)).startswith("ERROR:"))
        one = await self.login("one")
        two = await self.login("two")

        async def respond(peer, ok, reason=""):
            packet = await peer.receive_json(timeout=2)
            await peer.send_json(dict(messageType=4, replyTo=packet["serial"], isSuccess=ok,
                                      reason=reason, message="private-reply"))

        task = asyncio.create_task(self.post(toDevice="*"))
        await respond(two, False, "copyDisabled")
        await respond(one, True)
        result = await task
        self.assertEqual(result["outcomes"], {"one": "ok", "two": "copyDisabled"})
        self.assertEqual(result["successCount"], 1)
        self.assertIn("1 台", result["errorMessage"])
        self.assertNotIn("private-reply", str(result))
        task = asyncio.create_task(self.post(toDevice="*", txt=True))
        await respond(two, True)
        await respond(one, True)
        self.assertEqual(await task, "SUCCESS:2")
        task = asyncio.create_task(self.post(txt=True))
        await respond(two, False, "clipboardBusy")
        self.assertEqual(await task, "ERROR:剪贴板写入失败")
        task = asyncio.create_task(self.post())
        await respond(two, False, "unknown")
        self.assertEqual((await task)["outcomes"], {"two": "rejected"})

    async def test_timeout_disconnect_and_reply_correlation(self):
        one = await self.login("one")
        two = await self.login("two")
        task = asyncio.create_task(self.post(toDevice="one", maxWaitMs=150))
        packet = await one.receive_json(timeout=2)
        reply = dict(messageType=4, replyTo=packet["serial"], isSuccess=True)
        await two.send_json(reply)
        await one.send_json(dict(reply, replyTo=packet["serial"] + 1))
        timeout = await task
        self.assertEqual(timeout["devices"], {"one": False})
        self.assertEqual(timeout["outcomes"], {"one": "timeout"})
        self.assertIn("未知", timeout["errorMessage"])
        await one.send_json(reply)
        task = asyncio.create_task(self.post(toDevice="one"))
        await one.receive_json(timeout=2)
        await one.close()
        self.assertEqual((await asyncio.wait_for(task, 1))["outcomes"], {"one": "disconnected"})
        await self.route("one", [])
        await self.route("*", [("two", two, True)])


if __name__ == "__main__":
    unittest.main(verbosity=2)
