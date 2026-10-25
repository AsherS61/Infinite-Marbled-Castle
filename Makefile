BUILD := build
PARTS := imc
TYPE  ?= Release

.PHONY: all clean $(PARTS)

all:
	cmake -S . -B $(BUILD) -DCMAKE_BUILD_TYPE=$(TYPE)
	cmake --build $(BUILD)

$(PARTS):
	cmake -S . -B $(BUILD) -DCMAKE_BUILD_TYPE=$(TYPE)
	cmake --build $(BUILD) --target $@
	@echo "running ./$(BUILD)/$@"
	@./$(BUILD)/$@ $(ARGS)

clean:
	rm -rf $(BUILD)
