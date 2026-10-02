# The strict warning set our code builds with, as errors: sourced by build_ap.sh and tests/run.sh.
# shellcheck disable=SC2034
STRICT_WARNINGS="-Wall -Wextra -Wpedantic -Wold-style-cast -Wsign-conversion -Wconversion -Wnull-dereference
                 -Wuseless-cast -Wzero-as-null-pointer-constant -Wcast-qual -Wshadow -Wmissing-declarations
                 -Werror"
