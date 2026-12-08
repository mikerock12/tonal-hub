"""Exercise the queue editor in the debuggable fixture on an emulator."""
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time
import xml.etree.ElementTree as ET


ADB = os.environ.get("ADB", "adb")
PACKAGE = "app.tonal.android.benchmark"
ACTIVITY = PACKAGE + "/app.tonal.android.MainActivity"
OUTPUT = Path(sys.argv[1])
OUTPUT.mkdir(parents=True, exist_ok=True)
DUMP = f"/sdcard/tonal-queue-editor-{os.getpid()}.xml"


def adb(*args):
    return subprocess.check_output([ADB, *args], timeout=30)


def hierarchy():
    report = adb("shell", "uiautomator", "dump", DUMP)
    if b"dumped to" not in report:
        return []
    return list(ET.fromstring(adb("exec-out", "cat", DUMP)).iter("node"))


def matches(node, label):
    return any(node.get(key, "").casefold() == label.casefold() for key in ("text", "content-desc"))


def wait_for(*labels):
    deadline = time.monotonic() + 22
    while time.monotonic() < deadline:
        try:
            nodes = hierarchy()
        except (ET.ParseError, subprocess.CalledProcessError, subprocess.TimeoutExpired):
            nodes = []
        if all(any(matches(node, label) for node in nodes) for label in labels):
            return nodes
        time.sleep(0.3)
    screenshot("android-queue-diagnostic.png")
    (OUTPUT / "android-queue-logcat.txt").write_bytes(adb("logcat", "-d", "-s", "AndroidRuntime:E", "TonalTest:I"))
    raise AssertionError(f"Missing controls {labels}")


def center(nodes, label):
    node = next(n for n in nodes if matches(n, label))
    x1, y1, x2, y2 = map(int, re.findall(r"\d+", node.get("bounds")))
    return str((x1 + x2) // 2), str((y1 + y2) // 2)


def tap(nodes, label):
    adb("shell", "input", "tap", *center(nodes, label))


def screenshot(filename):
    (OUTPUT / filename).write_bytes(adb("exec-out", "screencap", "-p"))


def assert_order(nodes, *titles):
    """The rows must reach this top-to-bottom order; re-dump while a drag or edit settles."""
    deadline = time.monotonic() + 8
    while True:
        try:
            heights = [int(center(nodes, title)[1]) for title in titles]
        except StopIteration:
            heights = None
        if heights is not None and heights == sorted(heights):
            return
        if time.monotonic() >= deadline:
            raise AssertionError((titles, heights))
        time.sleep(0.3)
        try:
            nodes = hierarchy()
        except (ET.ParseError, subprocess.CalledProcessError, subprocess.TimeoutExpired):
            nodes = []


assert adb("shell", "getprop", "ro.kernel.qemu").strip() == b"1"
adb("shell", "am", "force-stop", PACKAGE)
adb("shell", "am", "start", "-W", "-n", ACTIVITY, "--ez", "queueEditorFixture", "true",
    "--ez", "mixWithDiscovery", "true")
nodes = wait_for("Editar", "Agora · Mix Fixture 1", "Arrastar Mix Fixture 2")
assert any(node.get("text", "").startswith("8 mús. · 3 álb. · 3 art.") for node in nodes)
screenshot("android-fila-01514.png")

start = center(nodes, "Arrastar Mix Fixture 2")
end = center(nodes, "Arrastar Mix Fixture 4")
adb("shell", "input", "swipe", *start, *end, "550")
nodes = wait_for("Mix Fixture 2", "Mix Fixture 3", "Mix Fixture 4")
assert_order(nodes, "Mix Fixture 3", "Mix Fixture 4", "Mix Fixture 2")

tap(nodes, "Editar")
nodes = wait_for("Marcar Mix Fixture 4", "Marcar Mix Fixture 2", "↑ Subir")
tap(nodes, "Marcar Mix Fixture 4")
tap(nodes, "Marcar Mix Fixture 2")
nodes = wait_for("↑ Subir", "↓ Descer", "Excluir")
screenshot("android-editar-fila-01514.png")
tap(nodes, "↑ Subir")
nodes = wait_for("Mix Fixture 2", "Mix Fixture 3", "Mix Fixture 4")
assert_order(nodes, "Mix Fixture 4", "Mix Fixture 2", "Mix Fixture 3")
tap(nodes, "↓ Descer")
nodes = wait_for("Mix Fixture 2", "Mix Fixture 3", "Mix Fixture 4")
assert_order(nodes, "Mix Fixture 3", "Mix Fixture 4", "Mix Fixture 2")
tap(nodes, "Excluir")
nodes = wait_for("Mix Fixture 3", "Concluir")
assert not any(node.get("text") in ("Mix Fixture 4", "Mix Fixture 2") for node in nodes)
tap(nodes, "Concluir")
nodes = wait_for("Limpar")
tap(nodes, "Limpar")
tap(wait_for("Limpar fila?", "Cancelar"), "Limpar")
wait_for("Agora · Mix Fixture 1", "1 mús. · 0 álb. · 0 art. · 0min 0s")
print("PASS queue summary, drag, batch up/down, removal and clear with current track retained")

adb("shell", "am", "force-stop", PACKAGE)
adb("shell", "am", "start", "-W", "-n", ACTIVITY, "--ez", "queueEditorFixture", "true")
nodes = wait_for("Agora · Mix Fixture 1", "Mix Fixture 3", "Mix Fixture 4")
x, y = center(nodes, "Mix Fixture 3")
# GestureDetector ignores a second tap less than 40 ms after the first
# (DOUBLE_TAP_MIN_TIME); one `input tap` can take about that long, so space the
# taps by 120 ms, still well inside the 300 ms double-tap window.
adb("shell", f"input tap {x} {y}; sleep 0.12; input tap {x} {y}")
nodes = wait_for("Agora · Mix Fixture 3", "Mix Fixture 2", "Mix Fixture 4", "Mix Fixture 5", "Mix Fixture 6",
                 "5 mús. · 1 álb. · 1 art. · 12min 0s")
assert_order(nodes, "Agora · Mix Fixture 3", "Mix Fixture 2", "Mix Fixture 4", "Mix Fixture 5", "Mix Fixture 6")
assert not any(matches(node, "Mix Fixture 3") or matches(node, "Mix Fixture 1") for node in nodes)
print("PASS Android double tap starts the selected occurrence and preserves every other upcoming track")

# 0.18.1: the sort button reorders upcoming entries through the same queue edit.
adb("shell", "am", "force-stop", PACKAGE)
adb("shell", "am", "start", "-W", "-n", ACTIVITY, "--ez", "queueEditorFixture", "true")
nodes = wait_for("Agora · Mix Fixture 1", "Mix Fixture 2", "Ordenar as próximas músicas da fila")
tap(nodes, "Ordenar as próximas músicas da fila")
tap(wait_for("Ordenar a fila", "Título A–Z"), "Título A–Z")
nodes = wait_for("Mix Fixture 2", "Mix Fixture 3", "Mix Fixture 4")
assert_order(nodes, "Mix Fixture 2", "Mix Fixture 3", "Mix Fixture 4")
tap(nodes, "Ordenar as próximas músicas da fila")
tap(wait_for("Ordenar a fila", "Título A–Z · tocar de novo inverte"), "Título A–Z · tocar de novo inverte")
# Z–A puts Fixture 2 last; on the small CI screen the search field (0.22.0) pushes it below
# the fold, so check the first four upcoming rows instead.
nodes = wait_for("Mix Fixture 6", "Mix Fixture 5", "Mix Fixture 4", "Mix Fixture 3")
assert_order(nodes, "Mix Fixture 6", "Mix Fixture 5", "Mix Fixture 4", "Mix Fixture 3")
assert any(node.get("text", "").startswith("Fila ordenada: Título Z–A") for node in nodes)
screenshot("android-fila-ordenar-0181.png")
tap(nodes, "Ordenar as próximas músicas da fila")
tap(wait_for("Ordenar a fila", "Ordem anterior (desfazer)"), "Ordem anterior (desfazer)")
nodes = wait_for("Mix Fixture 2", "Mix Fixture 3", "Mix Fixture 4")
assert_order(nodes, "Mix Fixture 2", "Mix Fixture 3", "Mix Fixture 4")
print("PASS Android queue sort menu: title A–Z, inverted Z–A and undo keep the current track")

# 0.22.1: position sort. With the queue unsorted, the first choice goes from the end to 1;
# choosing it again restores 1 → end.
tap(nodes, "Ordenar as próximas músicas da fila")
tap(wait_for("Ordenar a fila", "Posição 1 → fim"), "Posição 1 → fim")
nodes = wait_for("Mix Fixture 6", "Mix Fixture 5", "Mix Fixture 4", "Mix Fixture 3")
assert_order(nodes, "Mix Fixture 6", "Mix Fixture 5", "Mix Fixture 4", "Mix Fixture 3")
assert any(node.get("text", "").startswith("Fila ordenada: Posição fim → 1") for node in nodes)
tap(nodes, "Ordenar as próximas músicas da fila")
tap(wait_for("Ordenar a fila", "Posição fim → 1 · tocar de novo inverte"), "Posição fim → 1 · tocar de novo inverte")
nodes = wait_for("Mix Fixture 2", "Mix Fixture 3", "Mix Fixture 4")
assert_order(nodes, "Mix Fixture 2", "Mix Fixture 3", "Mix Fixture 4")
print("PASS Android queue position sort: end → 1 and back to 1 → end")

# 0.22.1: an engine track without metadata is never saved as "Faixa Spotify • <id>"; the
# fixture also checks the shared C++ queue window for Random over the whole collection.
report = None
for _ in range(40):
    try:
        raw = adb("exec-out", "cat", f"/sdcard/Android/data/{PACKAGE}/files/track-placeholder-checks.json")
        report = json.loads(raw.decode("utf-8")) if raw.strip().startswith(b"{") else None
    except subprocess.CalledProcessError:
        report = None
    if report and "pass" in report:
        break
    time.sleep(0.5)
(OUTPUT / "track-placeholder-checks.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
assert report and report.get("pass") is True, report
assert report.get("guestTrackChecks") is True, report
assert report.get("playbackMemoryChecks") is True, report
print(f"PASS Android unresolved track title, Jam guest track from the engine, playback memory JNI, repair query and full-collection Random window ({report['checks']} checks)")

def launch_long_queue(*extras):
    adb("shell", "am", "force-stop", PACKAGE)
    adb("shell", "am", "start", "-W", "-n", ACTIVITY, "--ez", "queueEditorFixture", "true",
        "--ez", "queueLongFixture", "true", *extras)


launch_long_queue()
wait_for("Agora · Faixa de teste 0", "500 mús. · 0 álb. · 0 art. · 24h 57min", "Editar")
wait_for("500 mús. · 0 álb. · 0 art. · 24h 57min", "Fila parcial do Spotify. A ordem atual foi preservada.")
print("PASS Android retained 499 upcoming tracks after a catalog failure")
launch_long_queue("--ez", "queueContextFromPlayer", "true")
wait_for("Agora · Faixa de teste 0", "500 mús. · 0 álb. · 0 art. · 24h 57min", "Editar")
print("PASS Android recovered 499 upcoming tracks from fresh player state")
launch_long_queue("--ez", "queueContextUnknown", "true")
nodes = wait_for("21 mús. · 0 álb. · 0 art. · 1h 0min", "Fila parcial do Spotify. A ordem atual foi preservada.")
assert any(matches(node, "Editar") and node.get("enabled") == "false" for node in nodes)
print("PASS an unverified 20-track window disables editing")

# 0.22.0: instant queue search (shared C++ index via JNI). The fixture tracks have no artist id,
# so no MusicBrainz request is made; matches come from title, artist and album.
def search_field(nodes):
    node = next(n for n in nodes if n.get("class") == "android.widget.EditText")
    x1, y1, x2, y2 = map(int, re.findall(r"\d+", node.get("bounds")))
    return str((x1 + x2) // 2), str((y1 + y2) // 2)


def type_search(nodes, text):
    adb("shell", "input", "tap", *search_field(nodes))
    # The emulator keyboard sometimes repeats a key ("ffixture"): check the field and retype.
    for _ in range(3):
        adb("shell", "input", "text", text.replace(" ", "%s"))
        time.sleep(0.6)
        field = next((n for n in hierarchy() if n.get("class") == "android.widget.EditText"), None)
        if field is None or field.get("text", "") == text:
            return
        adb("shell", "input", "keyevent", "KEYCODE_MOVE_END")
        for _ in range(len(field.get("text", "")) + 2):
            adb("shell", "input", "keyevent", "KEYCODE_DEL")


adb("shell", "am", "force-stop", PACKAGE)
adb("shell", "am", "start", "-W", "-n", ACTIVITY, "--ez", "queueEditorFixture", "true")
nodes = wait_for("Agora · Mix Fixture 1", "Mix Fixture 2", "Editar")
type_search(nodes, "fixture 4")
nodes = wait_for("Mix Fixture 4", "Tocar Mix Fixture 4", "Fila só com esta busca (1 música)")
assert not any(matches(node, "Mix Fixture 3") for node in nodes), "search must hide other rows"
assert any(node.get("text", "").startswith("1 de 5 músicas da fila") for node in nodes)
assert any(node.get("text", "").startswith("Encontrada por música") for node in nodes)
screenshot("android-fila-pesquisa-0220.png")
tap(nodes, "Tocar Mix Fixture 4")
# The current row stays above the results while searching. No KEYCODE_BACK here: when the
# keyboard is already hidden (small CI screen) it would close the queue dialog instead.
nodes = wait_for("Agora · Mix Fixture 4")
print("PASS Android queue search finds one track and Tocar starts it")

adb("shell", "am", "force-stop", PACKAGE)
adb("shell", "am", "start", "-W", "-n", ACTIVITY, "--ez", "queueEditorFixture", "true")
nodes = wait_for("Agora · Mix Fixture 1", "Mix Fixture 2", "Editar")
type_search(nodes, "test album")
nodes = wait_for("Fila só com esta busca (5 músicas)", "Tocar Mix Fixture 2")
adb("shell", "input", "keyevent", "KEYCODE_DEL")
adb("shell", "input", "keyevent", "KEYCODE_DEL")
adb("shell", "input", "keyevent", "KEYCODE_DEL")
adb("shell", "input", "keyevent", "KEYCODE_DEL")
adb("shell", "input", "keyevent", "KEYCODE_DEL")
adb("shell", "input", "text", "fixture%s5")
nodes = wait_for("Fila só com esta busca (1 música)", "Tocar Mix Fixture 5")
tap(nodes, "Fila só com esta busca (1 música)")
nodes = wait_for("Agora · Mix Fixture 1", "Tocar Mix Fixture 5")
assert any(node.get("text", "").startswith("2 mús.") for node in nodes), "queue must hold only the result"
assert any(node.get("text", "").startswith("Fila com só os resultados") for node in nodes)
screenshot("android-fila-so-busca-0220.png")
print("PASS Android 'Fila só com esta busca' keeps the current track and only the results")
