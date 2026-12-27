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
  files('dvfs.cpp', 'ioreport.cpp', 'smc.cpp'),
  include_directories : include_directories('.'),
  dependencies : [
    dependency('appleframeworks', modules : ['CoreFoundation', 'IOKit']),
  ],
)

darwin_sensors_dep = declare_dependency(
  link_with : [darwin_sensors, darwin_host_stats],
  include_directories : include_directories('.'),
  dependencies : [
    dependency('appleframeworks', modules : ['CoreFoundation', 'IOKit']),
  ],
)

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
    'darwin sensors',
    executable(
      'sensors_test',
      files('../tests/darwin/sensors_test.cpp'),
      dependencies : darwin_sensors_dep,
    ),
  )
endif
