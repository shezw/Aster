# Aster | A S T E R
# Software-only build and Linux execution-constraint audit | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
import argparse
import hashlib
import json
import os
import pathlib
import platform
import re
import subprocess
from single_frame import binary, run


def output(command):
    return subprocess.check_output(command,text=True,stderr=subprocess.STDOUT)


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--build',type=pathlib.Path,required=True)
    parser.add_argument('--output',type=pathlib.Path,required=True)
    parser.add_argument('--autovector',choices=['on','off'],required=True)
    args=parser.parse_args(); build=args.build.resolve()
    assert platform.system()=='Linux'
    cpus=sorted(os.sched_getaffinity(0)); assert cpus==[0],cpus
    assert pathlib.Path('/sys/fs/cgroup/cpuset.cpus.effective').read_text().strip()=='0'
    assert not pathlib.Path('/dev/dri').exists() and not pathlib.Path('/dev/nvidia0').exists()
    data={'platform':platform.platform(),'machine':platform.machine(),
          'compiler':output(['clang','--version']),'affinity':cpus,
          'compiler_default_target':output(['clang','-###','-O3','-c','-x','c','/dev/null']),
          'cpuset':pathlib.Path('/sys/fs/cgroup/cpuset.cpus.effective').read_text().strip(),
          'cpu_quota':pathlib.Path('/sys/fs/cgroup/cpu.max').read_text().strip(),
          'graphics_devices':[], 'autovector':args.autovector,'binaries':{},'compile_audit':{}}
    for name,file in [('playground',build/'compile_commands.json'),
                      ('cairo_native',build/'deps/cairo/native-build/compile_commands.json'),
                      ('cairo_profiled',build/'deps/cairo/profiled-build/compile_commands.json')]:
        commands=json.loads(file.read_text())
        for entry in commands:
            command=entry.get('command') or ' '.join(entry['arguments'])
            assert 'clang' in command and '-O3' in command
            for flag in ['-fno-vectorize','-fno-slp-vectorize']:
                assert (flag in command)==(args.autovector=='off'),(name,entry['file'],flag)
            assert not re.search(r'-m(?:cpu|arch|tune)=.*(?:apple|native)',command)
        data['compile_audit'][name]={'units':len(commands),'sha256':hashlib.sha256(file.read_bytes()).hexdigest(),
                                    'examples':commands[:1]}
    configs={
        'thorvg':build/'deps/config.h',
        'cairo':build/'deps/cairo/native-build/src/cairo-features.h',
        'pixman':build/'deps/cairo/native-build/subprojects/pixman/pixman/pixman-config.h'}
    data['features']={name:p.read_text() for name,p in configs.items()}
    assert '#define THORVG_CPU_ENGINE_SUPPORT 1' in data['features']['thorvg']
    for word in ['THORVG_THREAD_SUPPORT','THORVG_GL_ENGINE_SUPPORT','THORVG_WG_ENGINE_SUPPORT','THORVG_SIMD_VECTOR_SUPPORT']:
        assert '#define '+word not in data['features']['thorvg']
    for word in ['QUARTZ','GL_SURFACE','XCB','XLIB']:
        assert not re.search(r'^#define CAIRO_HAS_\w*'+word+r'\w*\s+1',data['features']['cairo'],re.M)
    assert not re.search(r'^#define USE_\w*(?:NEON|SIMD|SSE|AVX|MMX|VMX)\w*\s+1',data['features']['pixman'],re.M)
    for engine in ['thorvg','cairo']:
        path=binary(build,engine,'native'); deps=output(['ldd',str(path)])
        assert not re.search(r'lib(?:SDL|EGL|GL\.|GLES|vulkan|OpenCL|cuda|X11|xcb|wayland)',deps)
        undefined=output(['nm','-u',str(path)])
        assert 'pthread_create' not in undefined and 'GOMP_parallel' not in undefined
        sample=run(build,engine,'native','curves_static','fresh',1,800,480,True)
        assert sample['execution']['auto_vectorization_disabled']==(args.autovector=='off')
        data['binaries'][engine]={'sha256':hashlib.sha256(path.read_bytes()).hexdigest(),
                                  'dependencies':deps,'undefined_symbols':undefined,
                                  'constraint_probe':sample['execution']}
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n')
    print('PASS software-only, no graphics devices/libraries, CPU 0 only, one thread, matching Clang flags:',args.autovector)


if __name__=='__main__':main()
