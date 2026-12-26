# Packt ui/index.html als Zeichenfeld ins Plugin, damit es eine einzige Datei bleibt.
file(READ "${IN}" hex HEX)
string(LENGTH "${hex}" n)
math(EXPR n "${n} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "'\\\\x\\1'," bytes "${hex}")
file(WRITE "${OUT}" "namespace clapi {\nextern const char kUiHtml[];\nextern const unsigned long kUiHtmlSize;\nconst char kUiHtml[] = {${bytes}'\\0'};\nconst unsigned long kUiHtmlSize = ${n};\n}\n")
