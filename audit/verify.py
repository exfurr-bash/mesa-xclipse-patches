"""Build patched objects with local Mesa command lines in a separate directory."""
from pathlib import Path
import os, json, shlex, shutil, subprocess, tempfile

root = Path(__file__).resolve().parent
build = root / 'build'
build.mkdir(exist_ok=True)
full = Path.home() / 'mesa-xclipse-full'
unified = Path.home() / 'mesa-unified-drivers'
series_dir = root.parent / 'patches'
series = [series_dir / name for name in (series_dir / 'series').read_text().splitlines()[6:]]
optional_patches = sorted((root / 'patches').glob('*.patch'))
unified_patches = [series[0], *optional_patches[1:3]]  # Wayland build, no X11

def run(*args, cwd=root):
    return subprocess.run(args, cwd=cwd, check=True, stdout=subprocess.PIPE, text=True).stdout

for tree in (full, Path.home()/'mesa-xclipse-publish', Path.home()/'mesa-xclipse-termux', unified):
    selected = unified_patches if tree == unified else series + optional_patches
    run('git', 'apply', '--check', *selected, cwd=tree)
    print(tree.name, 'apply OK', len(selected), flush=True)

def compile_patches(tree, work, tmp, series):
    changed = {}
    for patch in series:
        for line in patch.read_text().splitlines():
            if line.startswith('+++ b/'):
                src = line[6:]
                (tmp/src).parent.mkdir(parents=True, exist_ok=True)
                if (tree/src).is_file() and not (tmp/src).exists():
                    shutil.copyfile(tree/src, tmp/src)
        # Keep git apply inside the isolated source copy even under a checkout.
        subprocess.run(['git', 'apply', '--no-index', patch], cwd=tmp, check=True,
                       env={**os.environ, 'GIT_CEILING_DIRECTORIES': str(tmp.parent)})
    if tree == unified:
        # This source predates the Termux pthread adaptation in patch 0004.
        subprocess.run(['git', 'apply', '--no-index', '--include=src/vulkan/wsi/wsi_common_display.c',
                        root.parent/'patches/0004-shared-infrastructure.patch'], cwd=tmp, check=True,
                       env={**os.environ, 'GIT_CEILING_DIRECTORIES': str(tmp.parent)})
    for path in tmp.rglob('*'):
        if path.is_file() and (tree/path.relative_to(tmp)).is_file() and path.read_bytes() == (tree/path.relative_to(tmp)).read_bytes():
            raise RuntimeError(f'Patch did not modify {path}')
    for item in json.loads((work/'compile_commands.json').read_text()):
        src = (work/item['file']).resolve()
        if not src.is_relative_to(tree) or not (tmp/src.relative_to(tree)).is_file():
            continue
        extra = []
        if tree == unified and src.name in ("radv_amdgpu_bo.c", "wsi_common_display.c", "zink_bo.c", "radv_formats.c"):
            # Isolate the two missing Termux headers from the AOSP include path.
            compat = tmp/'compat/vulkan'
            compat.mkdir(parents=True, exist_ok=True)
            for h in ('vk_android_native_buffer.h', 'vulkan_wayland.h'):
                shutil.copyfile(full/'include/vulkan'/h, compat/h)
            extra = ['-I'+str(compat.parent), '-I'+str(compat)]
            print("Unified: Vulkan header overlay for", src.name, flush=True)
        args = shlex.split(item['command'])
        old = args[args.index('-o')+1]
        new = tmp / Path(old).name
        flags = args[1:args.index('-MD')]
        compiler = [args[0], *extra, '-I'+str(tmp/'src'), '-I'+str(tmp/'src/x11'),
                    '-I'+str(tmp/'src/amd/common'), '-iquote'+str(src.parent), *flags]
        run(*compiler, '-c', tmp/src.relative_to(tree), '-o', new, cwd=work)
        if src.name == 'ac_linux_drm.c':
            run(*compiler, '-ffunction-sections', '-fdata-sections', root/'prime-test.c',
                '-Wl,--gc-sections,--wrap=__system_property_get,--wrap=amdgpu_bo_import',
                '-o', tmp/'prime-test', cwd=work)
            print(run(build/'no-drm',tmp/'prime-test').strip(), flush=True)
        if tree == full and src.name in ('amdgpu_bo.c', 'radv_amdgpu_bo.c'):
            radv = src.name.startswith('radv_')
            run(*compiler, '-ffunction-sections', '-fdata-sections',
                '-DTEST_RADV' if radv else '-DTEST_SI', '-c', root/'winsys-test.c',
                '-o', tmp/('radv-test.o' if radv else 'si-test.o'), cwd=work)
        changed[old] = str(new)
        print(tree.name, src.name, 'OK', flush=True)
    expected = {path.name for path in (tmp/'src').rglob('*.c')}
    built = {name for name in expected if any(k.endswith('/'+name+'.o') or k.endswith('_'+name+'.o') for k in changed)}
    if built != expected:
        raise RuntimeError(f'Missing compilation commands for {expected - built}')
    return changed

with tempfile.TemporaryDirectory(dir=build) as tmp:
    compile_patches(unified, unified/'build-wayland', Path(tmp), unified_patches)

def test_dri3(tmp, optional):
    # Compile exactly the patched functions, keeping requests and imports mocked.
    def functions(source, first, last):
        text = (tmp/'src'/source).read_text()
        start = text.index(first)
        return text[start:text.index('\n}', text.index(last, start)) + 2] + '\n'

    egl = 'egl/drivers/dri2/platform_x11_dri3.c'
    (tmp/'image-under-test.h').write_text(functions(
        egl, 'static void\ndri3_close_pixmap_fds(', '\ndri3_create_image_khr_pixmap_from_buffers('))
    (tmp/'loader-under-test.h').write_text(functions(
        'gallium/frontends/dri/loader_dri3_helper.c', 'struct dri_image *\nloader_dri3_create_image(',
        '\nloader_dri3_create_image_from_buffers('))
    tests = ['egl-fd-test', 'loader-test']
    if optional:
        (tmp/'fallback-under-test.h').write_text(
            functions('x11/x11_dri3.c', 'bool\nx11_dri3_check_xfixes(', 'bool\nx11_dri3_check_xfixes(') +
            functions(egl, 'bool\ndri3_x11_connect(', 'bool\ndri3_x11_connect('))
        tests.append('egl-fallback-test')
    for name in tests:
        run('clang', '-Wall', '-Werror', '-I'+str(tmp), name+'.c',
            *shlex.split(run('pkg-config', '--cflags', '--libs', 'libdrm', 'xcb-dri3', 'xcb-present', 'xcb-xfixes')),
            '-o', tmp/name)
        print(run(build/'no-drm', tmp/name).strip().splitlines()[-1], flush=True)

def build_variant(tmp, optional):
    work = full/'build-full'
    changes = compile_patches(full, work, tmp, series + optional_patches if optional else series)
    test_dri3(tmp, optional)
    if optional:
        run('clang', '-Wall', '-Werror', '-I'+str(tmp/'src/x11'), 'xfixes-test.c',
            next(o for k,o in changes.items() if k.endswith('/x11_dri3.c.o')),
            '-Wl,--wrap=xcb_get_extension_data,--wrap=xcb_xfixes_query_version,--wrap=xcb_xfixes_query_version_reply',
            '-lxcb', '-lxcb-dri3', '-lxcb-present', '-lxcb-xfixes', '-o', tmp/'xfixes-test')
        print(run(build/'no-drm', tmp/'xfixes-test').strip(), flush=True)
    lib = build/('guarded' if optional else 'series')/'lib'
    lib.mkdir(parents=True, exist_ok=True)
    installed = Path.home()/'opt/mesa-xclipse-full'
    for dest, source in [(lib.parent/'share',installed/'share'), (lib/'dri',installed/'lib/dri'),
                         (lib/'libgbm.so',installed/'lib/libgbm.so')]:
        if not dest.is_symlink():
            dest.symlink_to(source)
    if optional:
        run('clang', '-fPIC', '-c', 'fail-alloc.c', '-o', tmp/'fail.o')
    for archive in ['src/gallium/frontends/dri/libdri.a', 'src/x11/libloader_x11.a', 'src/glx/libglx.a', 'src/amd/common/libamd_common.a',
                    'src/vulkan/wsi/libvulkan_wsi.a', 'src/gallium/auxiliary/libgallium.a',
                    'src/gallium/winsys/sw/kms-dri/libswkmsdri.a',
                    'src/gallium/winsys/amdgpu/drm/libamdgpuwinsys.a', 'src/gallium/drivers/zink/libzink.a',
                    'src/gallium/drivers/radeonsi/libradeonsi.a']:
        if not optional and archive in ('src/x11/libloader_x11.a', 'src/glx/libglx.a'):
            continue
        objects = run('llvm-ar','t',archive,cwd=work).splitlines()
        assert any(obj in changes for obj in objects), archive
        new = tmp/Path(archive).name
        run('llvm-ar','rcsT',new,*(changes.get(obj,obj) for obj in objects),cwd=work)
        changes[archive] = str(new)
    for target in ['src/gallium/targets/dri/libgallium-26.3.0-devel.so',
                   'src/amd/vulkan/libvulkan_radeon.so',
                   'src/egl/libEGL_mesa.so','src/glx/libGLX_mesa.so']:
        args = shlex.split(run('ninja','-t','commands',target,cwd=work).splitlines()[-1])
        assert args[:3] == ['clang++','-o',target]
        dest = lib/Path(target).name
        if dest.is_symlink():
            raise RuntimeError(f'Refusing to replace symlink {dest}')
        args[2] = str(dest)
        if optional and 'libEGL' in target:
            args[3:3] = ['-Wl,--wrap=os_create_anonymous_file',str(tmp/'fail.o')]
        run(*(changes.get(arg,arg) for arg in args),cwd=work)
        changes[target] = str(dest)
        print('Linked',dest.name,flush=True)
        if 'libEGL' not in target and 'libGLX' not in target:
            radv = 'vulkan' in target
            test = tmp/('radv-test' if radv else 'si-test')
            # Reuse the target dependencies, replacing the winsys object with
            # the test translation unit that includes the same patched source.
            deps = [changes.get(a, a) for a in args[3:]
                    if a.endswith(('.a', '.so', '.o')) or a.startswith('-l')
                    if not a.endswith('radv_amdgpu_bo.c.o') and not a.startswith('-Wl,')]
            run('clang++', '-o', test, str(test)+'.o', '-Wl,--gc-sections',
                '-Wl,--wrap=amdgpu_bo_import,--wrap=drmPrimeFDToHandle',
                '-Wl,--start-group', *deps, '-Wl,--end-group', cwd=work)
            print(run(build/'no-drm', test).strip(), flush=True)
            continue
        alias = lib/(dest.name+'.0')
        if not alias.is_symlink():
            alias.symlink_to(dest.name)

for optional in (False, True):
    print("Testing series" + (" with optional patches" if optional else " only"), flush=True)
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        build_variant(Path(tmp), optional)
