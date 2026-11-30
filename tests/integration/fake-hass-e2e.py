# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
"""Loopback-only Home Assistant fixture for Android/Windows control panel testing."""

import argparse
import asyncio
import json
from functools import partial

from websockets.exceptions import ConnectionClosed
from websockets.legacy.server import serve


TOKEN = "fake-hass-e2e-not-a-credential"
SWITCH = "switch.e2e_lamp"
SENSOR = "sensor.e2e_temperature"
SUBSCRIBERS = {}
STATES = {
    SWITCH: {"entity_id": SWITCH, "state": "off", "attributes": {"friendly_name": "E2E Lamp"}},
    SENSOR: {
        "entity_id": SENSOR,
        "state": "23.5",
        "attributes": {"friendly_name": "E2E Temperature", "unit_of_measurement": "C"},
    },
}


def record(**fields):
    print(json.dumps(fields, separators=(",", ":")), flush=True)


async def send(socket, **message):
    await socket.send(json.dumps(message, separators=(",", ":")))


async def handle(socket, path, *, delay):
    if path != "/api/websocket":
        await socket.close(code=1008)
        return
    try:
        await send(socket, type="auth_required", ha_version="2026.11.0")
        auth = json.loads(await asyncio.wait_for(socket.recv(), timeout=5))
        if auth != {"type": "auth", "access_token": TOKEN}:
            await send(socket, type="auth_invalid", message="Test credentials required")
            await socket.close(code=1008)
            return
        await send(socket, type="auth_ok", ha_version="2026.11.0")
        record(event="authenticated")
        async for raw in socket:
            message = json.loads(raw)
            kind = message.get("type")
            identifier = message.get("id")
            if kind == "auth":
                record(event="duplicate_auth")
                await socket.close(code=1008)
                return
            if kind == "get_states":
                await send(socket, id=identifier, type="result", success=True, result=list(STATES.values()))
            elif kind == "subscribe_events" and message.get("event_type") == "state_changed":
                SUBSCRIBERS[socket] = identifier
                await send(socket, id=identifier, type="result", success=True, result=None)
                record(event="subscribed")
            elif kind == "call_service":
                service = message.get("service")
                target = message.get("target")
                allowed = message.get("domain") == "switch" and target == {"entity_id": SWITCH}
                success = allowed and service == "turn_on"
                record(event="service", service=service, target=target, success=success)
                if delay:
                    await asyncio.sleep(delay)
                if not success:
                    await send(socket, id=identifier, type="result", success=False,
                               error={"code": "hass_unknown_action", "message": "E2E rejection"})
                    continue
                old = STATES[SWITCH]
                new = {**old, "state": "on"}
                STATES[SWITCH] = new
                await send(socket, id=identifier, type="result", success=True, result=None)
                for peer, subscription in tuple(SUBSCRIBERS.items()):
                    try:
                        await send(peer, id=subscription, type="event", event={
                            "event_type": "state_changed",
                            "data": {"entity_id": SWITCH, "old_state": old, "new_state": new},
                        })
                    except ConnectionClosed:
                        SUBSCRIBERS.pop(peer, None)
            else:
                await send(socket, id=identifier, type="result", success=False,
                           error={"code": "unknown_command", "message": "Unsupported fixture request"})
    except (ConnectionClosed, asyncio.TimeoutError, ValueError, AttributeError):
        pass
    finally:
        SUBSCRIBERS.pop(socket, None)


async def main(delay):
    handler = partial(handle, delay=delay)
    async with serve(handler, "127.0.0.1", 0, max_size=16384, open_timeout=5) as server:
        record(event="listening", port=server.sockets[0].getsockname()[1])
        await asyncio.sleep(600)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--delay", type=int, choices=range(7), default=0, help="Service reply delay in seconds")
    asyncio.run(main(parser.parse_args().delay))
