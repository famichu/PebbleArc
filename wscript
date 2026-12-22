#
# This file is the default set of rules to compile a Pebble application.
#
# Feel free to customize this to your needs.
#
import os.path

top = '.'
out = 'build'


def options(ctx):
    ctx.load('pebble_sdk')


def configure(ctx):
    """
    This method is used to configure your build. ctx.load(`pebble_sdk`) automatically configures
    a build for each valid platform in `targetPlatforms`. Platform-specific configuration: add your
    change after calling ctx.load('pebble_sdk') and make sure to set the correct environment first.
    Universal configuration: add your change prior to calling ctx.load('pebble_sdk').
    """
    ctx.load('pebble_sdk')

    # ARC_PREVIEW=1 pebble build bakes the reference artwork's sample readings into the face so
    # the badge layout can be checked in the emulator, which has no phone-side plugins. Never
    # set it for a build you install on a watch.
    if os.environ.get('ARC_PREVIEW'):
        for platform_env in ctx.all_envs.values():
            platform_env.append_value('CFLAGS', '-DFACE_PREVIEW')

    # ARC_DARK=1 starts the face in the dark palette, for screenshotting the theme without a
    # phone-side settings page.
    if os.environ.get('ARC_DARK'):
        for platform_env in ctx.all_envs.values():
            platform_env.append_value('CFLAGS', '-DFACE_PREVIEW_DARK')

    # ARC_LIGHT=1 pretends the backlight is lit. QEMU keeps light_is_on() false while still
    # rendering the screenshot at full brightness, so this is the only way to exercise the
    # "backlight only" hand while it should be visible.
    if os.environ.get('ARC_LIGHT'):
        for platform_env in ctx.all_envs.values():
            platform_env.append_value('CFLAGS', '-DFACE_PREVIEW_LIGHT')

    # ARC_CHARGE=1 pretends the watch is on the dock. pebble emu-battery --charging is sent to
    # QEMU but never surfaces through battery_state_service_peek(), so this is the only way to
    # see the charging bolt here.
    if os.environ.get('ARC_CHARGE'):
        for platform_env in ctx.all_envs.values():
            platform_env.append_value('CFLAGS', '-DFACE_PREVIEW_CHARGE')


def build(ctx):
    ctx.load('pebble_sdk')

    build_worker = os.path.exists('worker_src')
    binaries = []

    cached_env = ctx.env
    for platform in ctx.env.TARGET_PLATFORMS:
        ctx.env = ctx.all_envs[platform]
        ctx.set_group(ctx.env.PLATFORM_NAME)
        app_elf = '{}/pebble-app.elf'.format(ctx.env.BUILD_DIR)
        ctx.pbl_build(source=ctx.path.ant_glob('src/c/**/*.c'), target=app_elf, bin_type='app')

        if build_worker:
            worker_elf = '{}/pebble-worker.elf'.format(ctx.env.BUILD_DIR)
            binaries.append({'platform': platform, 'app_elf': app_elf, 'worker_elf': worker_elf})
            ctx.pbl_build(source=ctx.path.ant_glob('worker_src/c/**/*.c'),
                          target=worker_elf,
                          bin_type='worker')
        else:
            binaries.append({'platform': platform, 'app_elf': app_elf})
    ctx.env = cached_env

    ctx.set_group('bundle')
    ctx.pbl_bundle(binaries=binaries,
                   js=ctx.path.ant_glob(['src/pkjs/**/*.js',
                                         'src/pkjs/**/*.json',
                                         'src/common/**/*.js']),
                   js_entry_file='src/pkjs/index.js')
