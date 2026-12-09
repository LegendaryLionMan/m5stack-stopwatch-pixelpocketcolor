import argparse
import json
import os
import subprocess
import sys
import time
from pathlib import Path

import serial


def esptool_command() -> list[str]:
    """Locate esptool: the installed module first, then PlatformIO's copy."""
    try:
        import esptool  # noqa: F401
        return [sys.executable, "-m", "esptool"]
    except ImportError:
        pass
    core = os.environ.get("PLATFORMIO_CORE_DIR") or str(Path.home() / ".platformio")
    script = Path(core) / "packages" / "tool-esptoolpy" / "esptool.py"
    if script.exists():
        return [sys.executable, str(script)]
    raise RuntimeError(
        "esptool not found: install it (pip install esptool) or set PLATFORMIO_CORE_DIR"
    )


# Firmware replies are written in pieces ("@JSON:", body, CR LF), and
# pyserial's readline() returns a partial line when its timeout expires.
# Reassemble complete lines here so a reply split across reads is not lost.
_rx_buffer = bytearray()


def read_line(ser: serial.Serial) -> bytes:
    """Return one complete line, or b"" if none completed within the timeout."""
    end = time.time() + (ser.timeout or 0.25)
    while True:
        idx = _rx_buffer.find(b"\n")
        if idx >= 0:
            line = bytes(_rx_buffer[: idx + 1])
            del _rx_buffer[: idx + 1]
            return line
        if time.time() >= end:
            return b""
        chunk = ser.read(ser.in_waiting or 1)
        if chunk:
            _rx_buffer.extend(chunk)



def open_port(port: str, do_reset: bool) -> serial.Serial:
    ser = serial.Serial(port, 115200, timeout=0.25)
    if do_reset:
        ser.dtr = False
        ser.rts = True
        time.sleep(0.12)
        ser.rts = False
        ser.dtr = True
        t0 = time.time()
        saw_download = False
        while time.time() - t0 < 2.2:
            raw = read_line(ser)
            if not raw:
                continue
            txt = raw.decode("utf-8", "replace").rstrip()
            if "waiting for download" in txt:
                saw_download = True
                break
            if "468x468 CO5300 ready" in txt or "First LVGL flush" in txt:
                break
        if saw_download:
            ser.close()
            _rx_buffer.clear()
            result = subprocess.run(
                esptool_command()
                + ["--port", port, "--before", "no_reset", "--after", "watchdog_reset", "read_mac"],
                check=False,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.PIPE,
                text=True,
            )
            if result.returncode != 0:
                detail = (result.stderr or "").strip().splitlines()[-1:] or ["no output"]
                raise RuntimeError(
                    f"esptool could not leave download mode (exit {result.returncode}): {detail[0]}"
                )
            time.sleep(0.6)
            ser = serial.Serial(port, 115200, timeout=0.25)
            ser.dtr = True
            ser.rts = False
    else:
        ser.dtr = True
        ser.rts = False
    return ser


def drain(ser: serial.Serial, seconds: float = 0.15) -> None:
    end = time.time() + seconds
    while time.time() < end:
        read_line(ser)


def send_cmd(ser: serial.Serial, cmd: str, payload: dict | None = None,
             timeout: float = 2.0, retries: int = 2) -> dict:
    if payload is not None:
        line = f"{cmd}:{json.dumps(payload, separators=(',', ':'))}\n"
    else:
        line = f"{cmd}\n"
    seen = []
    for _ in range(retries):
        ser.write(line.encode("utf-8"))
        ser.flush()
        end = time.time() + timeout
        while time.time() < end:
            raw = read_line(ser)
            if not raw:
                continue
            txt = raw.decode("utf-8", "replace").strip()
            if txt.startswith("@JSON:"):
                try:
                    obj = json.loads(txt[6:])
                    if obj.get("cmd") == cmd:
                        return obj
                except json.JSONDecodeError:
                    pass
            if txt:
                seen.append(txt)
        ser.write(b"\n")
        ser.flush()
        time.sleep(0.1)
    raise TimeoutError(f"Timed out waiting for @JSON reply to {cmd}; serial={seen}")


def wait_until_ready(ser: serial.Serial) -> None:
    end = time.time() + 18.0
    while time.time() < end:
        try:
            res = send_cmd(ser, "ping", timeout=1.0)
            if res.get("ok"):
                return
        except TimeoutError:
            time.sleep(0.2)
    raise RuntimeError("PIXELPOCKET COLOR device did not answer @JSON ping")


def run_idle_stage(ser: serial.Serial) -> dict:
    send_cmd(ser, "bench_idle")
    time.sleep(0.25)
    drain(ser, 0.05)
    send_cmd(ser, "reset_perf")
    time.sleep(3.0)
    return send_cmd(ser, "get_perf")


def run_active_stage(ser: serial.Serial) -> dict:
    send_cmd(ser, "bench_active")
    time.sleep(0.25)
    drain(ser, 0.05)
    send_cmd(ser, "reset_perf")
    time.sleep(3.0)
    perf = send_cmd(ser, "get_perf")
    send_cmd(ser, "bench_idle")
    return perf


def run_screen_burst(ser: serial.Serial) -> dict:
    send_cmd(ser, "bench_idle")
    time.sleep(0.2)
    drain(ser, 0.05)
    send_cmd(ser, "reset_perf")
    for screen in ("More", "Stats", "Settings", "Shop", "Stage") * 2:
        send_cmd(ser, "action", {"name": f"screen:{screen}"})
        time.sleep(0.32)
    perf = send_cmd(ser, "get_perf")
    send_cmd(ser, "action", {"name": "screen:Stage"})
    return perf


def print_summary(results: dict, baseline: dict | None = None) -> None:
    print(f"\n=== Hardware Benchmark: {results['label']} ({results['port']}) ===")
    hdr = f"{'Workload':<15} {'FPS':>6} {'Fast/Full':>9} {'Draw avg/max':>13} {'LVGL avg/max':>13} {'Flush avg/max':>14} {'KB/f':>6} {'LoopMax':>8} {'DRAM':>6}"
    print(hdr)
    print("-" * len(hdr))
    for name in ("idle_stage", "active_stage", "screen_burst"):
        w = results["workloads"][name]
        kb = (w["flush_avg_px"] * 2.0) / 1024.0
        fast_full = f"{w['draw_fast_count']}/{w['draw_full_count']}"
        d_us = f"{w['draw_avg_us']}/{w['draw_max_us']}"
        l_us = f"{w['lvgl_avg_us']}/{w['lvgl_max_us']}"
        f_us = f"{w['flush_avg_us']}/{w['flush_max_us']}"
        print(
            f"{name:<15} {w['flush_fps']:6.1f} {fast_full:>9} {d_us:>13} {l_us:>13} {f_us:>14} {kb:6.1f} {w['loop_max_us']:7d}u {w.get('dram_kb', 0):4d}K"
        )
        if baseline and name in baseline.get("workloads", {}):
            b = baseline["workloads"][name]
            def pct(new_v: float, old_v: float) -> str:
                if old_v <= 0:
                    return "n/a"
                return f"{((new_v - old_v) / old_v) * 100.0:+.1f}%"

            print(
                f"  vs {baseline['label']:<10} "
                f"FPS:{pct(w['flush_fps'], b['flush_fps'])}  "
                f"DrawAvg:{pct(w['draw_avg_us'], b['draw_avg_us'])}  "
                f"LvglAvg:{pct(w['lvgl_avg_us'], b['lvgl_avg_us'])}  "
                f"FlushAvg:{pct(w['flush_avg_us'], b['flush_avg_us'])}  "
                f"LoopMax:{pct(w['loop_max_us'], b['loop_max_us'])}"
            )


def main() -> int:
    ap = argparse.ArgumentParser(description="Benchmark PIXELPOCKET COLOR StopWatch hardware over USB serial")
    ap.add_argument("--port", default="COM3")
    ap.add_argument("--label", default="run")
    ap.add_argument("--out", default="")
    ap.add_argument("--compare", default="")
    ap.add_argument("--no-reset", action="store_true")
    args = ap.parse_args()

    try:
        ser = open_port(args.port, do_reset=not args.no_reset)
    except serial.SerialException as exc:
        print(f"ERROR: cannot open {args.port} (missing, or busy in another program "
              f"such as a serial monitor): {exc}", file=sys.stderr)
        return 2
    except RuntimeError as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2
    try:
        wait_until_ready(ser)
        probe = send_cmd(ser, "get_perf")
        if not probe.get("ok"):
            print("ERROR: Firmware does not expose get_perf. Flash -e m5stack-stopwatch-bench first.", file=sys.stderr)
            return 2

        workloads = {
            "idle_stage": run_idle_stage(ser),
            "active_stage": run_active_stage(ser),
            "screen_burst": run_screen_burst(ser),
        }
    finally:
        ser.close()

    results = {
        "label": args.label,
        "port": args.port,
        "timestamp": time.strftime("%Y-%m-%d %H:%M:%S"),
        "workloads": workloads,
    }
    if args.out:
        out_path = Path(args.out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(json.dumps(results, indent=2), encoding="utf-8")

    baseline = None
    if args.compare:
        baseline = json.loads(Path(args.compare).read_text(encoding="utf-8"))

    print_summary(results, baseline)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
