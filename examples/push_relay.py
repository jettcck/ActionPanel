"""ActionPanel text push relay. Run behind HTTPS for non-local access."""

import asyncio
import hmac
import json
import os
import time
from pathlib import Path

from aiohttp import web, WSMsgType

LIMIT = 30 * 1024


def create_app(user, code):
    user = user.strip()
    if not user or not code.strip() or len(user) > 128 or len(code) > 256:
        raise ValueError("Set ACTIONPANEL_USER and ACTIONPANEL_CODE (max 128/256 characters)")
    app = web.Application(client_max_size=LIMIT)
    # Keep devices in activation order. The last one receives unaddressed messages.
    devices = {}
    subscribers = set()
    pending = {}
    serial = 0

    def authorized(data, field):
        if not isinstance(data, dict) or not isinstance(data.get(field), str):
            return False
        try:
            return data.get("toUser") == user and hmac.compare_digest(
                data[field].encode("utf-8"), code.encode("utf-8")
            )
        except UnicodeError:
            return False

    async def home(request):
        return web.Response(
            text=Path(__file__).with_name("push.html").read_text(encoding="utf-8"),
            content_type="text/html",
            headers={"Cache-Control": "no-store", "X-Frame-Options": "DENY",
                     "Referrer-Policy": "no-referrer", "X-Content-Type-Options": "nosniff"},
        )

    def active_name():
        return next(reversed(devices), "")

    async def notify_activity(name):
        peer = devices.get(name)
        if peer in subscribers and not peer.closed:
            try:
                await peer.send_json({"messageType": 7, "active": name == active_name()})
            except (ConnectionError, RuntimeError):
                pass  # The receive loop handles disconnect and selection of the next device.

    async def activate(name):
        previous = active_name()
        if previous != name:
            devices[name] = devices.pop(name)
            await notify_activity(previous)
        await notify_activity(name)

    async def websocket(request):
        ws = web.WebSocketResponse(max_msg_size=LIMIT, heartbeat=30)
        await ws.prepare(request)
        try:
            data = await asyncio.wait_for(ws.receive_json(), 10)
        except (ValueError, TypeError, asyncio.TimeoutError):
            await ws.close()
            return ws
        device = data.get("toDevice") if isinstance(data, dict) else None
        ok = (authorized(data, "data") and data.get("messageType") == 5 and
              type(data.get("serial")) is int and data["serial"] == 1 and
              isinstance(device, str) and device == device.strip() and
              0 < len(device) <= 128 and "\x00" not in device and
              device != "*" and not device.startswith("!"))
        if not ok or device in devices:
            reply = {"messageType": 6, "replyTo": 1, "isSuccess": False}
            if ok:
                reply["reason"] = "deviceInUse"
            await ws.send_json(reply)
            await ws.close()
            return ws
        # Reserve the name before yielding, so two reconnects cannot displace each other.
        previous = active_name()
        devices[device] = ws
        if data.get("supportsActivity") is True:
            subscribers.add(ws)
        try:
            await ws.send_json({"messageType": 6, "replyTo": 1, "isSuccess": True, "active": True})
            await notify_activity(previous)
            async for msg in ws:
                if msg.type != WSMsgType.TEXT:
                    break
                try:
                    reply = msg.json()
                except ValueError:
                    break
                if not isinstance(reply, dict):
                    continue
                if (reply.get("messageType") == 8 and reply.get("operation") == "activate"
                        and ws in subscribers):
                    await activate(device)
                    continue
                if reply.get("messageType") != 4:
                    continue
                number = reply.get("replyTo")
                if type(number) is not int:
                    continue
                waiter = pending.get((ws, number))
                if waiter is not None and not waiter.done():
                    if reply.get("isSuccess") is True:
                        waiter.set_result("ok")
                    else:
                        # Forward only known outcome codes, never arbitrary text from a peer.
                        reason = reply.get("reason")
                        waiter.set_result(reason if reason in ("copyDisabled", "clipboardBusy") else "rejected")
        finally:
            subscribers.discard(ws)
            was_active = device == active_name()
            if devices.get(device) is ws:
                del devices[device]
            for (target, _), waiter in list(pending.items()):
                if target is ws and not waiter.done():
                    waiter.set_result("disconnected")
            if was_active:
                await notify_activity(active_name())
        return ws

    async def deliver(target, content, timeout):
        nonlocal serial
        serial += 1
        key = (target, serial)
        packet = json.dumps({"messageType": 2, "serial": serial, "operation": "copy",
                             "data": content}, ensure_ascii=False, separators=(",", ":"))
        if len(packet.encode("utf-8")) >= LIMIT:
            return "tooLarge"
        done = pending[key] = asyncio.get_running_loop().create_future()

        async def send_and_wait():
            await target.send_str(packet)
            return await done

        try:
            return await asyncio.wait_for(send_and_wait(), timeout)
        except asyncio.TimeoutError:
            return "timeout"
        except (ConnectionError, RuntimeError):
            return "disconnected"
        finally:
            pending.pop(key, None)

    async def authenticated_body(request):
        if request.content_type != "application/json":
            raise web.HTTPUnsupportedMediaType()
        try:
            data = await request.json()
        except (ValueError, UnicodeError):
            raise web.HTTPBadRequest() from None
        if not authorized(data, "code"):
            raise web.HTTPUnauthorized()
        return data

    async def list_devices(request):
        await authenticated_body(request)
        return web.json_response({"count": len(devices), "activeDevice": active_name(),
                                  "devices": list(reversed(devices))},
                                 headers={"Cache-Control": "no-store"})

    async def post(request):
        start = time.monotonic()
        data = await authenticated_body(request)
        plain = data.get("txt", False)
        if type(plain) is not bool:
            raise web.HTTPBadRequest()
        content = data.get("data")
        name = data.get("toDevice", "")
        delay = data.get("maxWaitMs", 3000)
        if (data.get("operation", "copy") != "copy" or not isinstance(content, str) or
                not content or "\x00" in content or not isinstance(name, str) or
                type(delay) is not int or not 1 <= delay <= 30000):
            raise web.HTTPBadRequest()
        if name in ("!", "!*") or name.startswith("!!") or name != name.strip() or len(name.removeprefix("!")) > 128:
            raise web.HTTPBadRequest()
        try:
            content.encode("utf-8")
        except UnicodeError:
            raise web.HTTPBadRequest() from None
        if name == "*":
            chosen = devices.copy()
        elif name.startswith("!"):
            chosen = {k: v for k, v in devices.items() if k != name[1:]}
        else:
            name = name or active_name()
            chosen = {name: devices[name]} if name in devices else {}
        if len(pending) + len(chosen) > 128:
            raise web.HTTPTooManyRequests()
        results = await asyncio.gather(*(deliver(ws, content, delay / 1000)
                                         for ws in chosen.values()))
        details = dict(zip(chosen, results))
        succeeded = results.count("ok")
        messages = {"ok": "已写入", "timeout": "等待回执超时，写入结果未知",
                    "disconnected": "连接中断，写入结果未知", "rejected": "设备拒绝写入",
                    "tooLarge": "消息过长", "copyDisabled": "未允许推送写入剪贴板",
                    "clipboardBusy": "剪贴板写入失败"}
        if not results:
            error = "未找到匹配的在线设备"
        elif succeeded == len(results):
            error = None
        elif len(set(results)) == 1:
            error = messages[results[0]]
        else:
            error = f"{len(results) - succeeded} 台设备未确认写入"
        headers = {"Cache-Control": "no-store"}
        if plain:
            text = f"SUCCESS:{succeeded}" if succeeded else f"ERROR:{error}"
            return web.Response(text=text, headers=headers)
        return web.json_response({"isSuccess": bool(succeeded), "successCount": succeeded,
                                  "timeCost": int((time.monotonic() - start) * 1000),
                                  "errorMessage": error, "outcomes": details,
                                  "devices": {key: status == "ok" for key, status in details.items()}},
                                 headers=headers)

    async def shutdown(application):
        await asyncio.gather(*(ws.close() for ws in list(devices.values())))

    app.on_shutdown.append(shutdown)
    app.router.add_get("/", home)
    app.router.add_get("/ws", websocket)
    app.router.add_post("/get/devices", list_devices)
    app.router.add_post("/to/quicker", post)
    return app


if __name__ == "__main__":
    web.run_app(create_app(os.getenv("ACTIONPANEL_USER", ""), os.getenv("ACTIONPANEL_CODE", "")),
                host="127.0.0.1", port=int(os.getenv("ACTIONPANEL_PORT", "18777")),
                access_log=None)
