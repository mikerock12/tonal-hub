"""0.28.0: profile with another name, suggestions while typing, unsafe choices and the 500 limit at saving. Synthetic AVD only."""
from pathlib import Path
import json, sys, time
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/playlist'))
import android_ui as ui
OUT = ROOT / 'out/android/text-identity-0280'; OUT.mkdir(parents=True, exist_ok=True)
PKG = ui.PKG


def nodes():
    for _ in range(15):
        try:
            return ui.dump()
        except Exception as error:
            if isinstance(error, AssertionError):
                raise
            time.sleep(.6)
    raise AssertionError('UI hierarchy unavailable')


def texts():
    return [n.get('text', '') for n in nodes()]


def has(value):
    return any(value in t for t in texts())


def find(value, scrolls=0, exact=False):
    """Visible enabled control whose text or description matches; scrolls the review when asked."""
    end = time.monotonic() + 25
    while time.monotonic() < end:
        for n in nodes():
            for field in ('text', 'content-desc'):
                got = n.get(field, '')
                if (got.lower() == value.lower() if exact else value.lower() in got.lower()) and n.get('enabled') == 'true':
                    return n
        if scrolls:
            scrolls -= 1
            ui.adb('shell', 'input', 'swipe', '400', '1050', '400', '650', '350')
        time.sleep(.4)
    raise AssertionError('missing: ' + value)


def click(value, scrolls=0, exact=False):
    ui.tap(find(value, scrolls, exact)); time.sleep(.5)


def shot(name):
    (OUT / name).write_bytes(ui.adb('exec-out', 'screencap', '-p', binary=True))


def start(*extra):
    ui.adb('shell', 'am', 'force-stop', PKG)
    ui.adb('shell', 'run-as', PKG, 'rm', '-rf', 'files/text-drafts')
    ui.adb('shell', 'am', 'start', '-W', '-n', PKG + '/app.tonal.android.MainActivity', '--ez', 'openTextPlaylist', 'true', '--ez', 'textPlaylistFixture', 'true', *extra)
    ui.wait_for('Interpretar e buscar'); ui.click('Interpretar e buscar'); ui.wait_for('Revisão pronta', timeout=120)


def main():
    assert ui.adb('shell', 'getprop', 'ro.kernel.qemu').strip() == '1' and 'Tonal_Local_20261015' in ui.adb('emu', 'avd', 'name')
    checks = []
    ui.adb('logcat', '-c')
    try:
        start('--ez', 'textPlaylistProfile', 'true')
        # The four HANABIE. lines answer with "花冷え。": the review offers the profile once, for the whole list.
        assert has('1 selecionadas'), texts()
        find('parecem ser do perfil 花冷え。', 4); shot('profile-hint.png')
        click('Sim, fixar nesta lista'); find('Perfil fixado: 花冷え。', 2)
        ui.wait_for('3 selecionadas', timeout=30); checks.append('profile_offered_and_pinned_without_new_queries')
        # Title in another alphabet: never included in silence.
        click('Confirmar esta gravação (versão alternativa ou ambígua): Perfect Matcha Day', 8); find('Confirmar esta gravação?'); shot('confirm.png')
        click('Confirmar', exact=True); checks.append('unsafe_choice_asks_first')
        # Suggestions: opening does not query; typing filters what is loaded; choosing resolves the line.
        for _ in range(8):
            names = nodes(); at = [i for i, n in enumerate(names) if 'Sem resultado' in n.get('text', '')]
            edits = [n for n in names[at[0]:] if n.get('text') == 'Editar busca'] if at else []
            if edits:
                break
            ui.adb('shell', 'input', 'swipe', '400', '1050', '400', '700', '350'); time.sleep(.5)
        ui.tap(edits[0]); find('Corrigir busca'); time.sleep(.5)
        fields = [n for n in nodes() if n.get('class') == 'android.widget.EditText']; assert len(fields) == 2, texts()
        ui.edit(fields[1], 'iconic'); time.sleep(1.2)
        assert any('ICONIC · 花冷え。' in t for t in texts()), texts()
        shot('suggestions-local.png'); checks.append('loaded_recordings_suggested')
        fields = [n for n in nodes() if n.get('class') == 'android.widget.EditText']
        ui.edit(fields[1], 'sugest'); ui.wait_for('Sugestão do Spotify', timeout=10); shot('suggestions-spotify.png')
        checks.append('spotify_asked_after_typing_pause')
        click('Sugestão do Spotify ·')
        ui.wait_for('Escolha manual', timeout=10); assert not has('Corrigir busca'); checks.append('suggestion_is_the_manual_choice')
        # User report: a draft with 500 songs, 17 of them missing, and 17 new ones that never entered.
        songs = "$'" + '\\n'.join(f'Nova - Extra {i}' for i in range(1, 18)) + "'"
        start('--ei', 'textPlaylistRows', '500', '--es', 'textAppendText', songs)
        find('483 selecionadas', 2)
        click('Adicionar mais músicas'); click('Adicionar ao final'); click('Substituir pendentes'); click('Conferir lista'); ui.wait_for('17 nova(s)'); shot('replace-500.png')
        click('Adicionar à playlist atual'); ui.wait_for('Revisão pronta', timeout=120)
        assert has('músicas da substituição foram resolvidas'), texts()
        find('500 ativas (17 substituídas) · 500 selecionadas', 2); shot('replaced-500.png'); checks.append('full_list_accepts_replacements')
        start('--ei', 'textPlaylistRows', '520')
        find('Desmarque 3 músicas para salvar', 2); checks.append('review_may_exceed_the_playlist')
        click('Personalizar'); click('Salvar no Tonalify'); ui.wait_for('Desmarque 3 músicas para salvar'); find('Confira as gravações'); shot('limit-at-saving.png')
        checks.append('limit_explained_when_saving')
        assert 'FATAL EXCEPTION' not in ui.adb('logcat', '-d', '-s', 'AndroidRuntime:E')
        checks.append('no_fatal_exception')
        report = {'passed': True, 'checks': checks, 'synthetic': True, 'realSpotifyWrites': 0, 'physicalPhone': False}
        (OUT / 'result.json').write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding='utf-8'); print(json.dumps(report, ensure_ascii=False))
    except Exception as error:
        shot('failure.png')
        (OUT / 'result.json').write_text(json.dumps({'passed': False, 'checks': checks, 'error': str(error)}, indent=2, ensure_ascii=False), encoding='utf-8'); raise
    finally:
        ui.adb('shell', 'am', 'force-stop', PKG)


if __name__ == '__main__':
    main()
