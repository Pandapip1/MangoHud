add_languages('objcpp', native : false)
add_project_arguments('-fobjc-arc', language : 'objcpp')

darwin_host_stats = static_library(
  'MangoHud_darwin_host_stats',
  files('host_stats.cpp'),
  include_directories : include_directories('.'),
)

darwin_host_stats_dep = declare_dependency(
  link_with : darwin_host_stats,
  include_directories : include_directories('.'),
)

darwin_sensors = static_library(
  'MangoHud_darwin_sensors',
  files('dvfs.cpp', 'ioreport.cpp', 'smc.cpp', 'key_state.cpp', 'metal_device.mm'),
  include_directories : include_directories('.'),
  dependencies : [
    dependency('appleframeworks', modules : ['CoreFoundation', 'IOKit', 'ApplicationServices', 'Carbon', 'Metal', 'Foundation']),
    dependency('xkbcommon'),
  ],
)

darwin_sensors_dep = declare_dependency(
  link_with : [darwin_sensors, darwin_host_stats],
  include_directories : include_directories('.'),
  dependencies : [
    dependency('appleframeworks', modules : ['CoreFoundation', 'IOKit', 'ApplicationServices', 'Carbon', 'Metal', 'Foundation']),
    dependency('xkbcommon'),
  ],
)

darwin_dep = darwin_sensors_dep

if get_option('tests').enabled()
  test(
    'darwin host stats',
    executable(
      'host_stats_test',
      files('../tests/darwin/host_stats_test.cpp'),
      dependencies : darwin_host_stats_dep,
    ),
  )
  test(
    'darwin control socket',
    executable(
      'control_socket_test',
      files('../tests/darwin/control_socket_test.cpp', '../src/control_socket_macos.cpp', '../src/diagnostics.cpp'),
      include_directories : include_directories('../src'),
      dependencies : spdlog_dep,
    ),
  )
  test(
    'darwin process gpu time',
    executable(
      'process_gpu_test',
      files('../tests/darwin/process_gpu_test.cpp', '../src/process_usage.cpp', '../src/fdinfo_gpu_time.cpp',
            '../src/process_gpu_time_macos.cpp', '../src/diagnostics.cpp', 'probes/gpu_spin.mm'),
      include_directories : [include_directories('../src'), include_directories('probes')],
      dependencies : [darwin_sensors_dep, spdlog_dep, dependency('appleframeworks', modules : ['Metal', 'Foundation'])],
    ),
  )
  test(
    'darwin key state',
    executable(
      'key_state_test',
      files('../tests/darwin/key_state_test.cpp'),
      dependencies : darwin_sensors_dep,
    ),
  )
  test(
    'darwin sensors',
    executable(
      'sensors_test',
      files('../tests/darwin/sensors_test.cpp'),
      dependencies : darwin_sensors_dep,
    ),
  )
endif

executable(
  'dvfs_probe',
  files('probes/dvfs_probe.cpp'),
  dependencies : dependency('appleframeworks', modules : ['CoreFoundation', 'IOKit']),
)

executable(
  'key_probe',
  files('probes/key_probe.cpp'),
  dependencies : dependency('appleframeworks', modules : ['ApplicationServices', 'Carbon']),
)

executable(
  'smc_dump',
  files('probes/smc_dump.cpp'),
  dependencies : darwin_sensors_dep,
)

executable(
  'smc_power_probe',
  files('probes/smc_power_probe.cpp', 'probes/gpu_spin.mm', '../src/process_gpu_time_macos.cpp', '../src/diagnostics.cpp'),
  include_directories : include_directories('../src'),
  dependencies : [darwin_sensors_dep, spdlog_dep, dependency('threads'), dependency('appleframeworks', modules : ['Metal', 'Foundation'])],
)

executable(
  'ane_channels_probe',
  files('probes/ane_channels_probe.cpp'),
  dependencies : [dependency('appleframeworks', modules : ['CoreFoundation', 'IOKit']), dependency('threads')],
)
