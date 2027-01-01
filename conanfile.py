from conan import ConanFile
from conan.tools.files import copy
from conan.tools.layout import basic_layout


class CtparsingConan(ConanFile):
    name = "ctparsing"
    version = "0.1.0"
    license = "Apache-2.0 WITH LLVM-exception"
    url = "https://github.com/alexios-angel/compile-time-parsing"
    homepage = "https://github.com/alexios-angel/compile-time-parsing"
    author = "Alexios Angel"
    description = "Lark grammars that the compiler reads, checks and parses text with"
    topics = ("parser", "lark", "earley", "constexpr", "compile-time", "header-only")
    package_type = "header-library"
    exports_sources = "include/*", "LICENSE", "NOTICE"
    no_copy_source = True

    def layout(self):
        basic_layout(self)

    def package(self):
        for name in ("LICENSE", "NOTICE"):
            copy(self, name, self.source_folder, f"{self.package_folder}/licenses")
        copy(self, "*.hpp", f"{self.source_folder}/include", f"{self.package_folder}/include")

    def package_id(self):
        self.info.clear()

    def package_info(self):
        self.cpp_info.bindirs = []
        self.cpp_info.libdirs = []
        self.cpp_info.set_property("cmake_target_name", "ctparsing::ctparsing")
