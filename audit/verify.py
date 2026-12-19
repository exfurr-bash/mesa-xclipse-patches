"""Build patched objects with local Mesa command lines in a separate directory."""
from pathlib import Path
import os, json, shlex, shutil, subprocess, tempfile

root = Path(__file__).resolve().parent
build = root / 'build'
build.mkdir(exist_ok=True)
full = Path.home() / 'mesa-xclipse-full'
unified = Path.home() / 'mesa-unified-drivers'
patches = sorted((root / 'patches').glob('*.patch'))
def run(*args, cwd=root):
    return subprocess.run(args, cwd=cwd, check=True, stdout=subprocess.PIPE, text=True).stdout

for tree in (full, Path.home()/'mesa-xclipse-publish', Path.home()/'mesa-xclipse-termux', unified):
    selected = patches[1:] if tree == unified else patches
    run('git', 'apply', '--check', *selected, cwd=tree)
    print(tree.name, 'apply OK', len(selected), flush=True)

def compile_patches(tree, work, tmp, series):
    changed = {}
    for patch in series:
        for line in patch.read_text().splitlines():
            if line.startswith('+++ b/'):
                src = line[6:]
                (tmp/src).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(tree/src, tmp/src)
        # Keep git apply inside the isolated source copy even under a checkout.
        subprocess.run(['git', 'apply', '--no-index', patch], cwd=tmp, check=True,
                       env={**os.environ, 'GIT_CEILING_DIRECTORIES': str(tmp.parent)})
    for path in tmp.rglob('*'):
        if path.is_file() and path.read_bytes() == (tree/path.relative_to(tmp)).read_bytes():
            raise RuntimeError(f'Patch did not modify {path}')
    for item in json.loads((work/'compile_commands.json').read_text()):
        src = (work/item['file']).resolve()
        if not src.is_relative_to(tree) or not (tmp/src.relative_to(tree)).is_file():
            continue
        extra = []
        if tree == unified and src.name == "radv_amdgpu_bo.c":
            # Isolate the two missing Termux headers from the AOSP include path.
            compat = tmp/'compat/vulkan'
            compat.mkdir(parents=True)
            for h in ('vk_android_native_buffer.h', 'vulkan_wayland.h'):
                shutil.copyfile(full/'include/vulkan'/h, compat/h)
            extra = ['-I'+str(compat.parent), '-I'+str(compat)]
            print("Unified RADV: two Termux headers from full (test overlay)", flush=True)
        args = shlex.split(item['command'])
        old = args[args.index('-o')+1]
        new = tmp / Path(old).name
        flags = args[1:args.index('-MD')]
        run(args[0], *extra, '-I'+str(tmp/'src/x11'), '-iquote'+str(src.parent), *flags,
            '-c', tmp/src.relative_to(tree), '-o', new, cwd=work)
        changed[old] = str(new)
        print(tree.name, src.name, 'OK', flush=True)
    assert len(changed) == (3 if tree == unified else 5)
    return changed

with tempfile.TemporaryDirectory(dir=build) as tmp:
    compile_patches(unified, unified/'build-wayland', Path(tmp), patches[1:])
with tempfile.TemporaryDirectory(dir=build) as tmp:
    tmp = Path(tmp)
    work = full/'build-full'
    changes = compile_patches(full, work, tmp, patches)
    run('clang', '-Wall', '-Werror', '-I'+str(tmp/'src/x11'), 'xfixes-test.c',
        next(o for k,o in changes.items() if k.endswith('/x11_dri3.c.o')),
        '-Wl,--wrap=xcb_get_extension_data,--wrap=xcb_xfixes_query_version,--wrap=xcb_xfixes_query_version_reply',
        '-lxcb', '-lxcb-dri3', '-lxcb-present', '-lxcb-xfixes', '-o', tmp/'xfixes-test')
    print(run(build/'no-drm', tmp/'xfixes-test').strip(), flush=True)
    lib = build/'candidate/lib'
    lib.mkdir(parents=True, exist_ok=True)
    installed = Path.home()/'opt/mesa-xclipse-full'
    for dest, source in [(lib.parent/'share',installed/'share'), (lib/'dri',installed/'lib/dri'),
                         (lib/'libgallium-26.3.0-devel.so',installed/'lib/libgallium-26.3.0-devel.so'),
                         (lib/'libgbm.so',installed/'lib/libgbm.so')]:
        if not dest.is_symlink():
            dest.symlink_to(source)
    run('clang', '-fPIC', '-c', 'fail-alloc.c', '-o', tmp/'fail.o')
    for archive in ['src/x11/libloader_x11.a', 'src/glx/libglx.a']:
        objects = run('llvm-ar','t',archive,cwd=work).splitlines()
        new = tmp/Path(archive).name
        run('llvm-ar','rcs',new,*(changes.get(obj,obj) for obj in objects),cwd=work)
        changes[archive] = str(new)
    for target in ['src/egl/libEGL_mesa.so','src/glx/libGLX_mesa.so']:
        args = shlex.split(run('ninja','-t','commands',target,cwd=work).splitlines()[-1])
        assert args[:3] == ['clang++','-o',target]
        dest = lib/Path(target).name
        args[2] = str(dest)
        if 'libEGL' in target:
            args[3:3] = ['-Wl,--wrap=os_create_anonymous_file',str(tmp/'fail.o')]
        run(*(changes.get(arg,arg) for arg in args),cwd=work)
        alias = lib/(dest.name+'.0')
        if not alias.is_symlink():
            alias.symlink_to(dest.name)
        print('Linked',dest.name)
