# Moves a finished circuit to the folder of the trials. The course goes last, because the
# build and the picker take it as the sign that the circuit is there.
file(MAKE_DIRECTORY "${TO}")
file(GLOB parts "${FROM}/${ID}.*")
list(REMOVE_ITEM parts "${FROM}/${ID}.course")
foreach(part IN LISTS parts ITEMS "${FROM}/${ID}.course")
  get_filename_component(name "${part}" NAME)
  file(RENAME "${part}" "${TO}/${name}")
endforeach()
