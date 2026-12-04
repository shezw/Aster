<!-- Aster | A S T E R | 2026-11-16
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Text controls development scene

Build the `aster_control_fixtures` target; run `aster_view_demo --app
build/runtime/control-fixtures/app --backend cairo` or choose `thorvg`. The same
fixture directory contains `app.astp` with STORE fonts and DEFLATE app sources.

Mouse caret/drag selection, native text input, Backspace/Delete, Tab, simple
Left/Right/Home/End selection and textarea Enter are connected. `beforeinput` can
cancel edits; `input` reports native mutations. Scripted value writes do not emit
input events. Password masking follows extended grapheme clusters. Read-only
fields can be focused/selected. IME preedit replaces the active range, displays an
underline, and supports commit/cancel; the SDL adapter supplies the candidate
window caret rectangle. A changed value emits `change` on commit/blur.

The native composition contract and SDL event translation are tested; see [Web Coverage](../../docs/web-coverage.md) and [Document / Script / View & Input API](../../docs/api/embedded/document-script-view.md) for current control and IME capabilities.
