# crashy

A highly customizable, in-process crash handler library for C++ applications.

## TODO

* lots and lots of testing (general, stack overflows)
* How should geode handle its raw exception codes used with RaiseException and Mod* ? should we provide a crashy::crash api or expose this info publiclcy
* Minimal mode should still write to some sink (file sink?) so report isnt lost? Or allow user sinks but that's riskier
* last-crashed marker, but maybe should be done geode side
* export macros
* Sigill instruction bytes parsing
* automated testing?