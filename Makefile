CC := C:/mingw64/bin/gcc.exe
CFLAGS := -fdiagnostics-color=always -O3 -I"./include"
LDFLAGS := -static -static-libgcc -static-libstdc++ -L"./lib" -lglut32 -lglu32 -lopengl32 -lm -lwinmm

SRC := main.c
EXE := main.exe

all: $(EXE)

$(EXE): $(SRC)
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

clean:
	rm -f $(EXE)