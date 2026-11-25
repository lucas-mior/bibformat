#!/bin/sh -e

# shellcheck disable=SC2086

dir=$(dirname "$(readlink -f "$0")")
cd "$dir" || exit

# shellcheck source=./cbase/common.sh
. "./cbase/common.sh"

program=$(common_get_program "$0")
script=$(basename "$0")
common_build_parse_args "$@"

case "$mode" in
build|check|cross|debug|debug-fast|fast_feedback|install|test|uninstall)
    ;;
*)
    common_build_unknown_mode
    ;;
esac

common_build_print_invocation "$script"

PREFIX="${PREFIX:-/usr/local}"
DESTDIR="${DESTDIR:-/}"

exe="bin/$program"
mkdir -p "$(dirname "$exe")"

CC=$(common_get_compiler "$mode")

CPPFLAGS="$CPPFLAGS -I$dir/cbase"

CFLAGS="$CFLAGS -std=c11"
CFLAGS="$CFLAGS -Wfatal-errors"

LDFLAGS="$LDFLAGS -lm"

case "$mode" in
debug)
    CFLAGS="$CFLAGS -g3 -Og"
    CPPFLAGS="$CPPFLAGS -DDEBUGGING=1"
    exe="bin/$program"
    ;;
debug-fast)
    CFLAGS="$CFLAGS -g2 -O2 -flto -march=native -ftree-vectorize"
    CFLAGS="$CFLAGS -fsanitize-trap=undefined"
    CPPFLAGS="$CPPFLAGS -DDEBUGGING=1"
    ;;
test)
    CFLAGS="$CFLAGS -g3 -Og -DDEBUGGING=1"
    ;;
build)
    CFLAGS="$CFLAGS -O2 -flto -march=native -ftree-vectorize"
    ;;
cross)
    common_build_cross_all windows
    cross="$target"

    CFLAGS="$CFLAGS -target $cross"

    case "$cross" in
    *windows*)
        exe="bin/$program.exe"
        ;;
    *)
        ;;
    esac
    ;;
fast_feedback)
    ;;
build|check|cross|debug|debug-fast|fast_feedback|install|test|uninstall)
    ;;
*)
    common_build_unknown_mode
    ;;
esac

case "$mode" in
fast_feedback)
    common_build_tags
    trace_on
    $CC $CPPFLAGS $CFLAGS -o "$exe" main.c $LDFLAGS && LC_ALL=C "$exe" --help
    trace_off
    ;;
uninstall)
    trace_on
    rm -f "${DESTDIR}${PREFIX}/bin/${program}"
    common_uninstall_opt "${program}.1" "${DESTDIR}${PREFIX}/man/man1/${program}.1"
    trace_off
    ;;
check)
    common_build_run_analyzers debug
    echo "static analysis finished."
    exit
    ;;
test)
    trace_on
    $CC $CPPFLAGS $CFLAGS -o "$exe" main.c $LDFLAGS
    trace_off
    ./tests/test_cli.sh "$exe"
    $CC $CPPFLAGS $CFLAGS -I. -o bin/bibformat_fixtures \
        tests/test_fixtures.c $LDFLAGS
    ./bin/bibformat_fixtures
    $CC $CPPFLAGS $CFLAGS -DTESTING_bib_tokenize=1 \
        -o bin/bibformat_tokenize_test \
        bib_tokenize.c $LDFLAGS
    ./bin/bibformat_tokenize_test
    $CC $CPPFLAGS $CFLAGS -DTESTING_bib_parse=1 \
        -o bin/bibformat_parse_test bib_parse.c $LDFLAGS
    ./bin/bibformat_parse_test
    $CC $CPPFLAGS $CFLAGS -DTESTING_bib_format=1 \
        -o bin/bibformat_format_test \
        bib_format.c $LDFLAGS
    ./bin/bibformat_format_test
    $CC $CPPFLAGS $CFLAGS -DTESTING_bib_wrap=1 \
        -o bin/bibformat_wrap_test bib_wrap.c $LDFLAGS
    ./bin/bibformat_wrap_test
    $CC $CPPFLAGS $CFLAGS -DTESTING_bib_sort=1 \
        -o bin/bibformat_sort_test bib_sort.c $LDFLAGS
    ./bin/bibformat_sort_test
    $CC $CPPFLAGS $CFLAGS -DTESTING_bib_dedup=1 \
        -o bin/bibformat_dedup_test bib_dedup.c $LDFLAGS
    ./bin/bibformat_dedup_test
    $CC $CPPFLAGS $CFLAGS -DTESTING_bib_escape=1 \
        -o bin/bibformat_escape_test \
        bib_escape.c $LDFLAGS
    ./bin/bibformat_escape_test
    $CC $CPPFLAGS $CFLAGS -DTESTING_bib_validate=1 \
        -o bin/bibformat_validate_test \
        bib_validate.c $LDFLAGS
    ./bin/bibformat_validate_test
    ;;
cross)
    common_build_tags

    trace_on
    $CC $CPPFLAGS $CFLAGS -o "$exe" main.c $LDFLAGS
    trace_off
    ;;
install)
    if [ ! -f "$exe" ]; then
        "$0" build
    fi
    trace_on
    install -Dm755 "$exe" "${DESTDIR}${PREFIX}/bin/${program}"
    common_install_opt -Dm644 "${program}.1" "${DESTDIR}${PREFIX}/man/man1/${program}.1"
    trace_off
    ;;
build|debug|debug-fast|fast_feedback)
    common_build_tags

    trace_on
    $CC $CPPFLAGS $CFLAGS -o "$exe" main.c $LDFLAGS
    trace_off
    ;;
esac
