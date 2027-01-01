# SPDX-License-Identifier: MPL-2.0
"""The desktop build as NBT Manager starts it (the health check without a
window; user launches under Xvfb with a controller socket, a data folder, the
car's speed and a phone page), the signed package and the notices."""

import hashlib
import io
import os
from pathlib import Path
import re
import resource
import select
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
APP = Path(os.environ.get("NBT_GARAGEBOOK_APP", ROOT / "build/nbt-garagebook-host"))
MGR_DIR = Path(os.environ.get("NBT_MGR_DIR", ROOT.parent / "manager"))
SDK_DIR = Path(os.environ.get("NBT_SDK_DIR", ROOT.parent / "sdk"))

PRESS, BACK = 1 << 0, 1 << 2  # the SDK's nbt/controller_wire.h
PAGE_FD = 11  # where NBT Manager passes the phone's page; kept free here
os.dup2(os.open(os.devnull, os.O_RDWR), PAGE_FD)


def xvfb():
    r, w = os.pipe()
    proc = subprocess.Popen(
        ["Xvfb", "-displayfd", str(w), "-screen", "0", "1280x480x24", "-nolisten", "tcp"],
        pass_fds=(w,), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.close(w)
    number = b""
    while not number.endswith(b"\n"):
        ready, _, _ = select.select([r], [], [], 10)
        chunk = os.read(r, 1) if ready else b""
        if not chunk:
            break
        number += chunk
    os.close(r)
    return proc, ":" + number.decode().strip()


class App:
    """The application, its log (standard error) read by line."""

    def __init__(self, env, args=(), pass_fds=()):
        full = {k: v for k, v in os.environ.items() if not k.startswith("NBT_") and k != "DISPLAY"}
        full.update(env)
        self.proc = subprocess.Popen([str(APP), *args], stdout=subprocess.DEVNULL,
                                     stderr=subprocess.PIPE, env=full, pass_fds=pass_fds,
                                     # A write past a limit fails instead of ending it.
                                     preexec_fn=lambda: signal.signal(signal.SIGXFSZ, signal.SIG_IGN))
        self.lines, self.seen, self.buf = [], [], b""

    def wait(self, pattern, timeout=20.0):
        regex, deadline = re.compile(pattern), time.monotonic() + timeout
        while True:
            while b"\n" in self.buf:
                raw, self.buf = self.buf.split(b"\n", 1)
                line = raw.decode(errors="replace")
                self.lines.append(line)
                self.seen.append(line)
            for i, line in enumerate(self.lines):
                if regex.search(line):
                    del self.lines[: i + 1]
                    return line
            fd = self.proc.stderr.fileno()
            left = deadline - time.monotonic()
            ready, _, _ = select.select([fd], [], [], max(0.0, left)) if left > 0 else ([], [], [])
            chunk = os.read(fd, 4096) if ready else b""
            if not chunk:
                raise AssertionError(f"no line matching {pattern!r}; saw {self.seen[-30:]!r}")
            self.buf += chunk

    def stop(self, sig=signal.SIGTERM):
        """Sends `sig` (None: only waits for the end) and returns the status."""
        if sig is not None and self.proc.poll() is None:
            self.proc.send_signal(sig)
        _, err = self.proc.communicate(timeout=20)
        self.buf += err
        return self.proc.returncode

    def cpu(self):
        parts = Path(f"/proc/{self.proc.pid}/stat").read_text().rsplit(") ", 1)[1].split()
        return (int(parts[11]) + int(parts[12])) / os.sysconf("SC_CLK_TCK")


@unittest.skipUnless(os.access(APP, os.X_OK), f"{APP} not built")
class CheckLaunchTest(unittest.TestCase):
    def test_reports_ready_and_touches_nothing(self):
        """As NBT Manager runs it after an install or an update: no display,
        ready on --ready-fd, heartbeats, then SIGTERM ends it with status 0.
        A damaged book in the data folder makes no difference to it."""
        with tempfile.TemporaryDirectory() as data:
            (Path(data) / "garagebook.dat").write_bytes(b"not a book")
            lease = tempfile.TemporaryFile()
            page = tempfile.TemporaryFile()
            os.dup2(page.fileno(), PAGE_FD)
            rfd, wfd = os.pipe()
            env = {"NBT_LAUNCH": "check", "NBT_DATA_DIR": data, "NBT_COMPANION_FD": str(PAGE_FD),
                   "NBT_BRIDGE_CAPS": "companion", "NBT_COMPANION_EVENTS": data + "/none"}
            fds = (wfd, lease.fileno(), PAGE_FD)
            app = App(env, ["--ready-fd", str(wfd), "--lease-fd", str(lease.fileno())], fds)
            os.close(wfd)
            try:
                app.wait(r"ready, 1280x480", timeout=5)
                for _ in range(2):  # ready, then a heartbeat
                    readable, _, _ = select.select([rfd], [], [], 5.0)
                    self.assertEqual(os.read(rfd, 1) if readable else b"", b"R")
                self.assertEqual(app.stop(), 0, app.seen[-20:])
                self.assertEqual([p.name for p in Path(data).iterdir()], ["garagebook.dat"])
                self.assertEqual((Path(data) / "garagebook.dat").read_bytes(), b"not a book")
                self.assertEqual(os.fstat(page.fileno()).st_size, 0)
                self.assertFalse([line for line in app.seen if "book:" in line or "speed" in line])
            finally:
                if app.proc.poll() is None:
                    app.proc.kill()
                os.close(rfd)


@unittest.skipUnless(os.access(APP, os.X_OK), f"{APP} not built")
@unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
class UserLaunchTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="nbt-garagebook-"))
        self.data, self.cds = self.tmp / "data", self.tmp / "cds"
        self.data.mkdir()
        self.cds.mkdir()
        self.page, self.events = self.tmp / "page", self.tmp / "events"
        self.page.touch()
        self.events.touch()
        self.x, self.display = xvfb()
        self.speed, self.odometer, self.clock = 0, None, None
        self.quiet = threading.Event()
        self.feeding = threading.Event()
        self.feeding.set()
        self.car = threading.Thread(target=self.drive, daemon=True)
        self.car.start()
        self.sequence = 0
        self.app_end = self.controller = None

    def tearDown(self):
        self.quiet.set()
        self.car.join()
        self.x.terminate()
        self.x.wait(timeout=5)
        shutil.rmtree(self.tmp, ignore_errors=True)

    def drive(self):
        """The car's values, new every 0.2 s, as NBT Manager writes them."""
        n = 0
        while not self.quiet.wait(0.2):
            if not self.feeding.is_set():
                continue
            n += 1
            for name, value in (("speedActual", self.speed), ("odometer", self.odometer)):
                if value is None:
                    continue
                self.give(f"driving.{name}", n, f'{{"{name}":{value}}}')
            if self.clock is not None:
                t = time.gmtime(time.time() + self.clock)
                self.give("vehicle.time", n, f'{{"time":{{"hour":{t.tm_hour},"minute":{t.tm_min},"second":{t.tm_sec},'
                          f'"date":{t.tm_mday},"month":{t.tm_mon},"weekday":{t.tm_wday},"year":{t.tm_year}}}}}')

    def give(self, name, sequence, value):
        temporary = self.tmp / "cds-new"
        temporary.write_text(f"{sequence} {value}\n")
        temporary.rename(self.cds / f"nbt-bridge1-cds-{name}")

    def start(self, book="book: first run, 0 records", settle=0.6):
        """`settle`: a push counts half a second after the page is up."""
        for end in (self.app_end, self.controller):
            if end:
                end.close()
        self.app_end, self.controller = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(self.app_end.close)
        self.addCleanup(self.controller.close)
        with open(self.page, "r+b") as page:
            os.dup2(page.fileno(), PAGE_FD)
        env = {
            "NBT_LAUNCH": "user", "DISPLAY": self.display, "LIBGL_ALWAYS_SOFTWARE": "1",
            "NBT_NO_AUDIO": "1", "NBT_DATA_DIR": str(self.data), "NBT_CDS_DIR": str(self.cds),
            "NBT_BRIDGE_CAPS": "show,controller,car-data,companion",
            "NBT_CONTROLLER_FD": str(self.app_end.fileno()),
            "NBT_COMPANION_FD": str(PAGE_FD), "NBT_COMPANION_EVENTS": str(self.events),
            "NBT_SETTING_DEBUG_LOG": "on", "TZ": "UTC",
        }
        app = App(env, pass_fds=(self.app_end.fileno(), PAGE_FD))
        self.addCleanup(lambda: app.proc.poll() is None and app.proc.kill())
        app.wait(r"ready, 1280x480")
        self.assertRegex("\n".join(app.seen), book)
        self.assertIn("phone page on", "\n".join(app.seen))
        self.sequence, self.rotation = 0, 0
        self.send()
        time.sleep(settle)
        return app

    def send(self, keys=0):
        self.sequence += 1
        self.controller.send(struct.pack("<BBBBIIi", 0x43, 1, 1, 0, self.sequence, keys, self.rotation))

    def tap(self, key, wait=0.2, held=0.03):
        self.send(key)
        time.sleep(held)
        self.send()
        time.sleep(wait)

    def turn(self, by, wait=0.1):
        self.rotation += by
        self.send()
        time.sleep(wait)

    def until(self, test, message, seconds=6):
        deadline = time.monotonic() + seconds
        while not test():
            self.assertLess(time.monotonic(), deadline, message)
            time.sleep(0.05)

    def widgets(self):
        return self.page.read_text().splitlines()[1:]

    def set_up(self, app):
        """The first run's page: straight to Done."""
        self.turn(4)
        self.tap(PRESS)  # Done
        if self.odometer:
            self.turn(1)
            self.tap(PRESS)  # it matches the cluster
        app.wait(r"disk work took")
        self.assertTrue((self.data / "garagebook.dat").is_file())

    def test_a_book_is_kept_between_launches(self):
        self.odometer = 139100
        app = self.start()
        app.wait(r"the car gives its mileage")
        self.until(lambda: any("not checked with the cluster yet" in w for w in self.widgets()),
                   f"phone: {self.widgets()}")
        self.set_up(app)
        self.until(lambda: any("read from the car" in w for w in self.widgets()), "no mileage from the car")
        time.sleep(0.3)
        # Home: Log a job, the first item of the catalog. The date and the car's
        # own mileage are filled in, so the next stop is Review.
        self.tap(PRESS)
        self.turn(6)  # past the five bundles and "Several jobs": engine oil
        self.tap(PRESS)
        self.tap(PRESS, wait=0.8)  # Review
        self.tap(PRESS)  # Save
        app.wait(r"disk work took")
        self.until(lambda: any("86,433 mi, read from the car" in w for w in self.widgets()),
                   f"phone: {self.widgets()}")
        # Driven on: shown at once, written when the program ends.
        before = (self.data / "garagebook.dat").read_bytes()
        self.odometer = 139200
        self.until(lambda: any("86,495 mi, read" in w for w in self.widgets()), f"phone: {self.widgets()}")
        self.assertEqual((self.data / "garagebook.dat").read_bytes(), before)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        self.assertNotEqual((self.data / "garagebook.dat").read_bytes(), before)

        self.odometer = None
        (self.cds / "nbt-bridge1-cds-driving.odometer").unlink()
        app = self.start("book: loaded, 1 records")
        self.until(lambda: any("86,495 mi, read" in w for w in self.widgets()), f"phone: {self.widgets()}")
        # The phone looks at the history; what it sends reaches nothing else.
        self.until(lambda: "choice\tview" in self.page.read_text(), "no phone page")
        self.events.write_text("1\tview\tHistory\n2\trows\t1\n3\trows\t@0\n")
        self.until(lambda: any(re.match(r"list\trows\t[^\t]+\t1\t0\t1\tEngine oil: Serviced, .*, 86,433 mi$", w)
                               for w in self.widgets()), "no history on the phone")
        self.assertRegex(self.widgets()[1], r"^text\tCar 1, as of \d\d/\d\d/\d{4} \d?\d:\d\d [AP]M$")
        self.events.write_text("4\tview\tSchedule\n5\tfilter\tUnknown\n")
        self.until(lambda: "text\tNothing here." in self.widgets(), "no filter on the phone")
        self.events.write_text("6\tfilter\tAll\n")
        self.until(lambda: any(w.startswith("list\trows\tSchedule\t1\t0\t1\tEngine oil: ") for w in self.widgets()),
                   "no schedule on the phone")
        self.assertLessEqual({w.split("\t")[0] for w in self.widgets()}, {"title", "text", "choice", "list"})
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_a_job_is_logged_while_driving(self):
        self.speed, self.odometer = 57, 139100
        app = self.start()
        app.wait(r"the car gives its mileage")
        self.set_up(app)
        time.sleep(0.3)
        self.tap(PRESS)  # Log a job
        self.turn(6)
        self.tap(PRESS)  # engine oil
        self.odometer += 1
        time.sleep(1.5)
        self.tap(PRESS, wait=0.8)  # Review
        self.tap(PRESS)  # Save
        app.wait(r"disk work took")
        self.until(lambda: any("read from the car" in w for w in self.widgets()), f"phone: {self.widgets()}")
        self.feeding.clear()  # the feed stops: the mileage is not the car's of now for long
        self.until(lambda: any("read from the car" in w and "/" in w for w in self.widgets()),
                   f"phone: {self.widgets()}", seconds=15)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        app = self.start("book: loaded, 1 records")
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_the_date_is_the_one_the_car_shows(self):
        """The head unit's clock runs on UTC here, the car's 23 hours behind:
        that is another date, whenever this runs."""
        def as_of(offset):
            now = time.time() + offset
            return {time.strftime("%m/%d/%Y", time.gmtime(now + s)) for s in (-60, 0)}

        def shown(offset):
            return any(re.search(rf"as of {d} ", w) for d in as_of(offset) for w in self.widgets())

        self.clock = -23 * 3600
        app = self.start()
        self.until(lambda: shown(self.clock), f"phone: {self.widgets()}")
        self.clock = -72 * 3600  # no time zone does that
        self.until(lambda: shown(0), f"phone: {self.widgets()}")
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_a_long_back_hold_quits_from_a_page(self):
        app = self.start()
        self.send(BACK)
        app.wait(r"BACK held: closing", timeout=3)
        self.assertEqual(app.stop(None), 0, app.seen[-20:])
        self.assertEqual(list(self.data.iterdir()), [], "a look at the first page wrote a file")

    def test_a_firm_back_press_goes_one_page_back_then_closes(self):
        """Longer than the SDK's tap, shorter than its hold."""
        app = self.start()
        self.set_up(app)
        time.sleep(0.3)
        self.tap(PRESS)  # Log a job
        self.turn(6)
        self.tap(PRESS)  # engine oil: two pages from the dashboard
        for _ in range(2):
            self.tap(BACK, held=0.7)
            self.assertIsNone(app.proc.poll(), "one press went back more than a page")
        self.tap(BACK, held=0.7)
        app.wait(r"BACK: closing", timeout=3)
        self.assertEqual(app.stop(None), 0, app.seen[-20:])

    def test_a_second_push_on_the_entry_in_idrive_opens_nothing(self):
        """It is read once the page is up, or back: BACK then still closes from
        the dashboard. Half a second later a push counts."""
        app = self.start()
        self.set_up(app)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        for how in ("start", "show", "pause"):
            for late in (False, True):
                with self.subTest(how=how, late=late):
                    app = self.start("book: loaded", settle=0)
                    if how == "show":
                        time.sleep(0.8)
                        app.proc.send_signal(signal.SIGUSR1)
                        time.sleep(0.05)
                    elif how == "pause":
                        time.sleep(0.8)
                        app.proc.send_signal(signal.SIGSTOP)
                        if not late:
                            self.tap(PRESS, wait=0)  # as iDrive took the screen
                        time.sleep(3.2)
                        app.proc.send_signal(signal.SIGCONT)
                    if late:
                        time.sleep(0.8)
                    if late or how != "pause":
                        self.tap(PRESS)
                    time.sleep(0.5)
                    self.tap(BACK, wait=0.5)
                    self.assertEqual(app.proc.poll() is None, late, app.seen[-5:])
                    self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_a_lost_controller_link_is_not_a_back_press(self):
        app = self.start()
        self.set_up(app)
        time.sleep(0.3)
        self.send(BACK)
        time.sleep(0.6)
        self.sequence += 1  # the link drops with BACK still down
        self.controller.send(struct.pack("<BBBBIIi", 0x43, 1, 0, 0, self.sequence, 0, self.rotation))
        time.sleep(1)
        self.assertIsNone(app.proc.poll(), "a lost link closed the app from the dashboard")
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_a_damaged_book_is_kept(self):
        (self.data / "garagebook.dat").write_bytes(b"GBOOK\r\n\x1a" + bytes(200))
        app = self.start("book: damaged, 0 records")
        self.until(lambda: any("needs attention" in w for w in self.widgets()), "the phone was not told")
        self.tap(BACK)
        app.wait(r"BACK: closing", timeout=3)
        self.assertEqual(app.stop(None), 0)
        self.assertEqual((self.data / "garagebook.dat").read_bytes(), b"GBOOK\r\n\x1a" + bytes(200))
        self.assertEqual([p.name for p in self.data.iterdir()], ["garagebook.dat"])

    def test_a_refused_page_is_sent_to_the_phone_again(self):
        """Nothing else happens in between that would bring a new page."""
        app = self.start()
        self.until(lambda: any(w.startswith("text\tCar 1") for w in self.widgets()), "no phone page")
        soft, hard = resource.prlimit(app.proc.pid, resource.RLIMIT_FSIZE)
        resource.prlimit(app.proc.pid, resource.RLIMIT_FSIZE, (0, hard))  # its writes fail now
        self.events.write_text("1\tview\tHistory\n")
        app.wait(r"the phone page could not be written")
        self.assertFalse(any("No records yet" in w for w in self.widgets()))
        resource.prlimit(app.proc.pid, resource.RLIMIT_FSIZE, (soft, hard))
        self.until(lambda: any("No records yet" in w for w in self.widgets()), "not sent again", seconds=20)
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_a_page_as_it_was_is_sent_again_after_a_failure(self):
        """The write that failed may have reached the phone: going back to the
        page from before it has to write that one again."""
        app = self.start()
        self.until(lambda: any(w.startswith("text\tCar 1") for w in self.widgets()), "no phone page")
        soft, hard = resource.prlimit(app.proc.pid, resource.RLIMIT_FSIZE)
        resource.prlimit(app.proc.pid, resource.RLIMIT_FSIZE, (0, hard))
        self.events.write_text("1\tview\tHistory\n")
        app.wait(r"the phone page could not be written")
        self.events.write_text("1\tview\tHistory\n2\tview\tHome\n")
        time.sleep(0.3)
        self.page.write_text("0\ntext\thalf a page")  # what the failed write left there
        resource.prlimit(app.proc.pid, resource.RLIMIT_FSIZE, (soft, hard))
        self.until(lambda: any(w.startswith("text\tCar 1") for w in self.widgets()), "not sent again", seconds=20)
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_it_rests_and_survives_a_lost_controller(self):
        app = self.start()
        time.sleep(0.5)
        for lost in (False, True):
            if lost:
                self.app_end.shutdown(socket.SHUT_RDWR)
            start = app.cpu()
            time.sleep(2)
            self.assertLess(app.cpu() - start, 0.4, f"busy while idle (controller lost: {lost})")
        self.assertIsNone(app.proc.poll())
        self.assertEqual(app.stop(), 0, app.seen[-20:])


def manifest(package):
    """The lines a package says of itself: after magic, sizes and version."""
    data = package.read_bytes()
    size = struct.unpack(">8sIIQ", data[:24])[1]
    return data[24:24 + size].decode().splitlines()


def asset(package, name):
    """A file from the package's assets: after the signature the executable's
    zstd frame, then one with the files as a tar archive."""
    data = package.read_bytes()
    size = struct.unpack(">8sIIQ", data[:24])[1]
    says = dict(line.split("=", 1) for line in manifest(package) if "=" in line)
    start = 24 + size + 384 + int(says["executable_stored"])
    archive = subprocess.run(["zstd", "-dc"], input=data[start:], check=True, capture_output=True).stdout
    if len(archive) != int(says["assets_size"]) or hashlib.sha256(archive).hexdigest() != says["assets_sha256"]:
        raise AssertionError("the assets are not what the manifest says")
    with tarfile.open(fileobj=io.BytesIO(archive)) as tar:
        return tar.extractfile(name).read()


class PackageTest(unittest.TestCase):
    def test_make_package_builds_for_each_head_unit(self):
        """The documented command, with this checkout's own modules."""
        verify = MGR_DIR / "build" / "nbt-verify"
        built = {"armle-v7": ("qnx6.5-armv7le", ROOT / "build/nbt-garagebook.so"),
                 "x86": ("qnx6.5-x86", ROOT / "build-x86/nbt-garagebook.so")}
        if not verify.exists() or not all(payload.exists() for _, payload in built.values()):
            if os.environ.get("NBT_REQUIRE_PACKAGES"):
                self.fail("the modules or build/nbt-verify are missing")
            self.skipTest("the modules or the manager's build/nbt-verify are not built")
        with tempfile.TemporaryDirectory() as tmp:
            key, public = Path(tmp) / "app.key", Path(tmp) / "app.pub"
            subprocess.run(["openssl", "genrsa", "-out", key, "3072"], check=True, capture_output=True)
            subprocess.run(["openssl", "rsa", "-in", key, "-pubout", "-out", public], check=True, capture_output=True)
            for cpu, (platform, payload) in built.items():
                out = Path(tmp) / f"{platform}.nbt"
                made = subprocess.run(["make", "package", f"QNX_CPU={cpu}", f"PACKAGE_INPUT={payload}", f"PACKAGE={out}",
                                       f"APP_KEY={key}", "APP_VERSION=0.1.0", "APP_SEQ=1000",
                                       f"NBT_MGR_DIR={MGR_DIR.resolve()}", f"NBT_SDK_DIR={SDK_DIR.resolve()}"],
                                      cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(made.returncode, 0, made.stdout + made.stderr)
                for other in ("qnx6.5-armv7le", "qnx6.5-x86"):
                    code = subprocess.run([str(verify), "--platform", other, str(out), str(public), "garagebook",
                                           "nbt_6.5_armv7"], capture_output=True).returncode
                    self.assertEqual(code == 0, other == platform, f"{platform} package on {other}")

    def test_nbt_manager_takes_the_package(self):
        """Signed with a throw-away key, for both head units; one changed byte
        is refused."""
        verify = MGR_DIR / "build" / "nbt-verify"
        if not (MGR_DIR / "tools/package.py").exists() or not verify.exists():
            self.skipTest("the manager's tools/package.py or build/nbt-verify is missing")
        if not shutil.which("openssl"):
            self.skipTest("openssl is missing")
        built = {"qnx6.5-armv7le": ROOT / "build/nbt-garagebook.so", "qnx6.5-x86": ROOT / "build-x86/nbt-garagebook.so"}
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            key, public = tmp / "app.key", tmp / "app.pub"
            subprocess.run(["openssl", "genrsa", "-out", key, "3072"], check=True, capture_output=True)
            subprocess.run(["openssl", "rsa", "-in", key, "-pubout", "-out", public], check=True, capture_output=True)
            for platform, payload in built.items():
                if not payload.exists():  # a stand-in: an ELF header with the SDK's NBT ABI note
                    elf = bytearray(52)
                    elf[:7] = b"\x7fELF\x01\x01\x01"
                    note = struct.pack("<III", 4, 12, 1) + b"NBT\0" + struct.pack("<III", 1, 1, 1)
                    struct.pack_into("<HHI", elf, 16, 3, 40 if "arm" in platform else 3, 1)
                    struct.pack_into("<I", elf, 28, 52)
                    struct.pack_into("<HHH", elf, 40, 52, 32, 1)
                    payload = tmp / f"{platform}.so"
                    payload.write_bytes(bytes(elf) + struct.pack("<IIIIIIII", 4, 84, 0, 0, len(note), len(note), 4, 4) + note)
                package = tmp / f"{platform}.nbt"
                subprocess.run([sys.executable, "-B", str(MGR_DIR / "tools/package.py"), "@release/package.args",
                                "--version", "0.1.0", "--sequence", "1000", "--platform", platform, "--assets", "legal", "--key", str(key),
                                "--output", str(package), str(payload)], cwd=ROOT, check=True, capture_output=True)
                command = [str(verify), "--platform", platform, str(package), str(public), "garagebook", "nbt_6.5_armv7"]
                out = subprocess.run(command, check=True, capture_output=True, text=True).stdout.splitlines()
                for line in ("app=garagebook", "bridge=1.11", "bridge-uses=show,controller,runner",
                             "bridge-optional=status,live-settings,gamepad,touch,car-data,companion,number-keys",
                             "bridge-cds=driving.speedActual,driving.odometer,vehicle.time"):
                    self.assertIn(line, out)
                self.assertEqual(asset(package, "NOTICE.txt"), (ROOT / "legal/NOTICE.txt").read_bytes())
                data = bytearray(package.read_bytes())
                data[-1] ^= 1
                package.write_bytes(data)
                self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)


class NoticeTest(unittest.TestCase):
    def test_the_notices_are_current(self):
        if not (SDK_DIR / "tools/third_party_notices.py").exists():
            self.skipTest("no SDK checkout for its notices")
        check = subprocess.run([sys.executable, str(ROOT / "tools/make_notice.py"), "--check"],
                               env=dict(os.environ, NBT_SDK_DIR=str(SDK_DIR)), capture_output=True, text=True)
        if check.returncode and "no picolibc notices" in check.stderr:
            self.skipTest("no NBT toolchain for its notices")
        self.assertEqual(check.returncode, 0, check.stderr)


if __name__ == "__main__":
    unittest.main()
