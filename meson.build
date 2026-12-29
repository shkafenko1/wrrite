project('wrrite', 'c', version: '0.5.0', default_options: ['c_std=c17', 'warning_level=2'])
gtk = [dependency('gtk4', version: '>=4.6'), dependency('glib-2.0', version: '>=2.72')]
sources = files('src/window.c', 'src/modal.c', 'src/file_manager.c', 'src/editor.c', 'src/session.c', 'src/document.c', 'src/settings.c', 'src/files.c')
assets = custom_target('assets', input: ['data/style.css','data/icons.svg'],
  output: 'assets.h', command: [find_program('python3'), files('data/embed.py'), '@INPUT@', '@OUTPUT@'])
executable('wrrite', 'src/main.c', sources, assets, dependencies: gtk, c_args: ['-Wno-unused-parameter', '-Wno-deprecated-declarations'], install: true)
install_data('data/io.github.wrrite.Editor.desktop', install_dir: get_option('datadir') / 'applications')
install_data('data/io.github.wrrite.Editor.svg', install_dir: get_option('datadir') / 'icons/hicolor/scalable/apps')
session_test = executable('session-test', 'tests/session.c', 'src/session.c', 'src/document.c', 'src/files.c',
  build_by_default: false, include_directories: include_directories('src'), dependencies: gtk,
  c_args: ['-Wno-unused-parameter', '-Wno-deprecated-declarations'])
test('session', session_test)
ui_test = executable('ui-test', 'tests/ui.c', sources, assets,
  build_by_default: false, include_directories: include_directories('src'), dependencies: gtk,
  c_args: ['-Wno-unused-parameter', '-Wno-deprecated-declarations'])
test('commands', ui_test, args: ['--commands'])
test('ui', ui_test, timeout: 10)
