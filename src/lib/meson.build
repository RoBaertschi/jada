dependencies = [
  dependency('llvm', method : 'config-tool'),
  dependency('threads'),
]

sources = ['jada_lib.c']

jada_inc = include_directories('include')

jada_lib = library(
  'jada',
  [sources],
  dependencies : dependencies,
  include_directories : jada_inc,
  install : true,
)

jada_dep = declare_dependency(
  dependencies : dependencies,
  include_directories : jada_inc,
  link_with : [jada_lib],
)
