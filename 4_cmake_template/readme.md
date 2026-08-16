## cmake 那些事儿

Here is a personal C++ Make project template.

- all the lib have their own test folders.
- the public include files are in the include/ folder, the private headers are in the src/ folder.
- the public headers are using `target_include_directories()` to expose the include path, in the while the private headers are using relative path to include.
