# Test autonome : mélodie sur le buzzer piézo (PKMCS1818E20A0-R1) sur IO15.
# Projet séparé : ne touche pas au firmware principal.
cmake_minimum_required(VERSION 3.22)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(buzzer-test)
