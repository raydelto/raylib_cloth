TARGET = cloth

all:
	g++ -std=c++20 main.cpp -lraylib -o $(TARGET) -Wall

clean:
	rm $(TARGET)