"""ActionPanel text push relay. Run behind HTTPS for non-local access."""

import asyncio
import hmac
import json
import os
from pathlib import Path

from aiohttp import web, WSMsgType

LIMIT = 30 * 1024


def create_app(user, code):
    user = user.strip()
    if not user or not code.strip() or len(user) > 128 or len(code) > 256:
        raise ValueError("Set ACTIONPANEL_USER and ACTIONPANEL_CODE (max 128/256 characters)")
    app = web.Application(client_max_size=LIMIT)
    devices = {}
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
        devices[device] = ws
        try:
            await ws.send_json({"messageType": 6, "replyTo": 1, "isSuccess": True})
            async for msg in ws:
                if msg.type != WSMsgType.TEXT:
                    break
                try:
                    reply = msg.json()
                except ValueError:
                    break
                if not isinstance(reply, dict) or reply.get("messageType") != 4:
                    continue
                number = reply.get("replyTo")
                if type(number) is not int:
                    continue
                waiter = pending.get((ws, number))
                if waiter is not None and not waiter.done():
                    waiter.set_result(reply.get("isSuccess") is True)
        finally:
            if devices.get(device) is ws:
                del devices[device]
            for (target, _), waiter in list(pending.items()):
                if target is ws and not waiter.done():
                    waiter.set_result(False)
        return ws

    async def deliver(target, content, timeout):
        nonlocal serial
        serial += 1
        key = (target, serial)
        packet = json.dumps({"messageType": 2, "serial": serial, "operation": "copy",
                             "data": content}, ensure_ascii=False, separators=(",", ":"))
        if len(packet.encode("utf-8")) > LIMIT:
            return False
        done = pending[key] = asyncio.get_running_loop().create_future()
        try:
            await target.send_str(packet)
            return await asyncio.wait_for(done, timeout)
        except (ConnectionError, RuntimeError, asyncio.TimeoutError):
            return False
        finally:
            pending.pop(key, None)

    async def post(request):
        if request.content_type != "application/json":
            raise web.HTTPUnsupportedMediaType()
        try:
            data = await request.json()
        except (ValueError, UnicodeError):
            raise web.HTTPBadRequest() from None
        if not authorized(data, "code"):
            raise web.HTTPUnauthorized()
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
            name = name or next(reversed(devices), "")
            chosen = {name: devices[name]} if name in devices else {}
        if len(pending) + len(chosen) > 128:
            raise web.HTTPTooManyRequests()
        results = await asyncio.gather(*(deliver(ws, content, delay / 1000)
                                         for ws in chosen.values()))
        return web.json_response({"isSuccess": any(results), "successCount": sum(results),
                                  "devices": dict(zip(chosen, results))})

    async def shutdown(application):
        await asyncio.gather(*(ws.close() for ws in list(devices.values())))

    app.on_shutdown.append(shutdown)
    app.router.add_get("/", home)
    app.router.add_get("/ws", websocket)
    app.router.add_post("/to/quicker", post)
    return app


if __name__ == "__main__":
    web.run_app(create_app(os.getenv("ACTIONPANEL_USER", ""), os.getenv("ACTIONPANEL_CODE", "")),
                host="127.0.0.1", port=int(os.getenv("ACTIONPANEL_PORT", "18777")),
                access_log=None)
