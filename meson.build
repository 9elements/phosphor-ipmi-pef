project(
  'phosphor-ipmi-pef',
  'cpp',
  default_options: ['cpp_std=c++23'],
  license: 'Apache-2.0',
  version: '0.1',
  meson_version: '>=1.1',
)

nlohmann_json_dep = dependency('nlohmann_json', include_type: 'system')
sdbusplus = dependency('sdbusplus')
phosphor_logging_dep = dependency('phosphor-logging')

# Generate config.h
conf_data = configuration_data()
conf_data.set_quoted('PEF_PERSIST_DIR_PATH', get_option('pef-persist-dir-path'))

configure_file(output: 'config.hpp',
               configuration: conf_data)

# Install default config and tables
install_data('src/config.json', install_dir: get_option('pef-persist-dir-path'))
install_data('src/filters.json', install_dir: get_option('pef-persist-dir-path'))

#
executable(
  'phosphor-ipmi-pef',
  [
    'src/main.cpp',
    'src/pef-manager.cpp',
    'src/pef-config.cpp',
    'src/pef-filter.cpp',
    'src/pef-alert.cpp',
  ],
  dependencies: [
    sdbusplus,
    phosphor_logging_dep,
    nlohmann_json_dep,
  ],
  install_dir: get_option('bindir'),
  install: true,
)
