
#!/bin/sh

# Exit codes:
# 0 - success
# 2 - invalid arguments
# 3 - source file not found
# 4 - Output marker missing or invalid
# 5 - unsupported source extension
# 6 - compiler not found
# 7 - compilation failed
# 8 - temporary directory or installation failed

if [ "$#" -ne 1 ]; then
    echo "Usage: $0 source-file" >&2
    exit 2
fi

src=$1

if [ ! -f "$src" ] || [ ! -r "$src" ]; then
    echo "Error: source file does not exist or is unreadable" >&2
    exit 3
fi

src_dir=$(dirname "$src") || exit 3
src_base=$(basename "$src") || exit 3

src_dir=$(CDPATH= cd "$src_dir" && pwd) || exit 3
src="$src_dir/$src_base"


case "$src_base" in
    *.c)
        compiler=cc
        mode=c
        ;;
    *.cc|*.cpp|*.cxx|*.C)
        compiler=c++
        mode=c
        ;;
    *.tex)
        compiler=pdflatex
        mode=tex
        ;;
    *)
        echo "Error: unsupported source extension" >&2
        exit 5
        ;;
esac

output_name=$(
    awk -v mode="$mode" '

    function extract(s, p, t) {
        p = index(s, "Output:")

        if (p == 0)
            return

        t = substr(s, p + 7)
        sub(/^[ \t\r]+/, "", t)
        sub(/[ \t\r].*$/, "", t)

        if (t != "") {
            result = t
            found = 1
        }
    }

    BEGIN {
        in_comment = 0
        found = 0
    }

    {
        if (mode == "tex") {
            # Find an unescaped % character.

            for (i = 1; i <= length($0); i++) {
                if (substr($0, i, 1) == "%") {
                    n = 0

                    for (j = i - 1; j >= 1 &&
                         substr($0, j, 1) == "\\"; j--)
                        n++

                    if (n % 2 == 0) {
                        extract(substr($0, i + 1))
                        break
                    }
                }
            }
        } else {
            # Parse C/C++ comments.
            # Ignore string and character literals.

            i = 1
            line = $0

            while (i <= length(line)) {
                if (in_comment) {
                    if (substr(line, i, 2) == "*/") {
                        extract(comment)
                        comment = ""
                        in_comment = 0
                        i += 2

                        if (found)
                            exit
                    } else {
                        comment = comment substr(line, i, 1)
                        i++
                    }
                } else if (substr(line, i, 2) == "//") {
                    extract(substr(line, i + 2))
                    break
                } else if (substr(line, i, 2) == "/*") {
                    in_comment = 1
                    comment = ""
                    i += 2
                } else if (substr(line, i, 1) == "\"" ||
                           substr(line, i, 1) == "\047") {
                    quote = substr(line, i, 1)
                    i++

                    while (i <= length(line)) {
                        ch = substr(line, i, 1)

                        if (ch == "\\") {
                            i += 2
                        } else if (ch == quote) {
                            i++
                            break
                        } else {
                            i++
                        }
                    }
                } else {
                    i++
                }

                if (found)
                    exit
            }
        }

        if (found)
            exit
    }

    END {
        if (found)
            print result
    }

    ' "$src"
) || exit 4

case "$output_name" in
    ""|.*|*/*|*\\*|*[!A-Za-z0-9._-]*)
        echo "Error: missing or invalid Output filename" >&2
        exit 4
        ;;
esac

if [ "$output_name" = "$src_base" ]; then
    echo "Error: output must not overwrite source" >&2
    exit 4
fi

# Check compiler availability.

if ! command -v "$compiler" >/dev/null 2>&1; then
    echo "Error: compiler not found: $compiler" >&2
    exit 6
fi

# Temporary directory and cleanup.

tmp=

cleanup() {
    if [ -n "$tmp" ] && [ -d "$tmp" ]; then
        rm -rf "$tmp"
    fi
}

trap cleanup 0
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 131' QUIT
trap 'exit 143' TERM

tmp=$(mktemp -d "${TMPDIR:-/tmp}/unix-build.XXXXXX") || {
    echo "Error: cannot create temporary directory" >&2
    exit 8
}

# Compile inside the temporary directory.

case "$mode" in
    c)
        if ! (
            cd "$tmp" &&
            "$compiler" "$src" -o result
        ); then
            echo "Error: compilation failed" >&2
            exit 7
        fi

        built_file="$tmp/result"
        ;;

    tex)
        if ! (
            cd "$tmp" &&
            "$compiler" \
                -interaction=nonstopmode \
                -halt-on-error \
                -jobname=result \
                "$src"
        ); then
            echo "Error: TeX compilation failed" >&2
            exit 7
        fi

        built_file="$tmp/result.pdf"

        if [ ! -f "$built_file" ]; then
            echo "Error: PDF was not generated" >&2
            exit 7
        fi
        ;;
esac

# Install the resulting file next to the source.

if ! mv "$built_file" "$src_dir/$output_name"; then
    echo "Error: cannot install output file" >&2
    exit 8
fi

echo "Build successful: $src_dir/$output_name"
exit 0
