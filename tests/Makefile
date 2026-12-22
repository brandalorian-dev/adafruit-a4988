CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Imock -I../src

.PHONY: test clean
test: test_a4988
	./test_a4988

test_a4988: test_a4988.cpp $(wildcard mock/* ../src/* ../examples/ThreeMotorUseCases/*)
	$(CXX) $(CXXFLAGS) -o $@ test_a4988.cpp ../src/A4988Stepper.cpp

clean:
	rm -f test_a4988
