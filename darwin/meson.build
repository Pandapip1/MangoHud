darwin_host_stats = static_library(
  'MangoHud_darwin_host_stats',
  files('host_stats.cpp'),
  include_directories : include_directories('.'),
)

darwin_host_stats_dep = declare_dependency(
  link_with : darwin_host_stats,
  include_directories : include_directories('.'),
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
endif
