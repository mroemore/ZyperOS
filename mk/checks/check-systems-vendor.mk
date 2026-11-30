CHECKS += check-systems-vendor
#| every device's own shelf list (`config/systems-<id>.cfg`) names only cores its `vendor/`
#| carries: a name it lacks is a shelf that opens onto nothing, which `mk/payload.sh` refuses at
#| image time; `config/systems.cfg` (the default, whose missing cores are built with
#| `mk/build-*.sh`) is not checked, and no `vendor/` is a skip, as `check-corepins` has none
