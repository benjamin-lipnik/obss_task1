CC       = gcc
CFLAGS   = -Wall -Wextra -O2 -std=c99
LDLIBS   = -lm
WFDB_CFLAGS := $(shell wfdb-config --cflags 2>/dev/null)
WFDB_LIBS   := $(shell wfdb-config --libs   2>/dev/null)

LDLIBS  += $(WFDB_LIBS)

TARGET   = qrs_detect
SRC      = qrs_detect.c

DATA_DIR ?= ./mitdb/1.0.0
EVAL_DIR ?= ./eval
RECORD   ?= 100
LOG      ?= eval.log

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) $(WFDB_CFLAGS) -o $@ $< $(LDLIBS)

evaluate: $(TARGET)
	@mkdir -p $(EVAL_DIR)
	@./$(TARGET) $(DATA_DIR)/$(RECORD) > /dev/null
	@cp $(DATA_DIR)/$(RECORD).hea $(DATA_DIR)/$(RECORD).atr $(EVAL_DIR)/
	@cp $(RECORD).asc $(EVAL_DIR)/
	@(cd $(EVAL_DIR) && wrann -r $(RECORD) -a qrs < $(RECORD).asc)
	@(cd $(EVAL_DIR) && bxb -r $(RECORD) -a atr qrs) \
	    | awk 'BEGIN{se="?";pp="?"} \
	           /QRS sensitivity/            {se=$$3} \
	           /QRS positive predictivity/  {pp=$$4} \
	           END{printf "%s: QRS sensitivity %s, QRS pos predictivity %s\n", \
	                       "$(RECORD)", se, pp}'

evaluate-all: $(TARGET)
	@: > $(LOG)
	@for f in $(DATA_DIR)/*.hea; do \
		r=$$(basename $$f .hea); \
		if [ ! -f $(DATA_DIR)/$$r.atr ]; then \
			echo "== $$r (no .atr, skipping) =="; \
			continue; \
		fi; \
		$(MAKE) --no-print-directory evaluate RECORD=$$r >> $(LOG) || exit 1; \
	done
	@cat $(LOG)

clean:
	rm -f $(TARGET) *.o *.qrs *.asc $(LOG)
	rm -rf $(EVAL_DIR)

.PHONY: all evaluate evaluate-all clean
