#!/usr/bin/env python3
"""Apply checked, idempotent Windows fixes to the pinned Notcurses source."""

import pathlib
import sys


def patch_input(source):
    path = source / "src/lib/in.c"
    text = path.read_text()

    def replace(old, new):
        nonlocal text
        if new in text:
            return
        if text.count(old) != 1:
            raise RuntimeError(f"Notcurses source changed; cannot apply fix: {old[:80]!r}")
        text = text.replace(old, new, 1)

    replace(
        "  HANDLE stdinhandle;   // handle to input terminal for MSFT Terminal",
        "  HANDLE stop_event;    // apl1: cooperative Windows input shutdown\n"
        "  HANDLE stdinhandle;   // handle to input terminal for MSFT Terminal",
    )
    replace(
        "i->stdinhandle = ti->inhandle;",
        "i->stdinhandle = ti->inhandle;\n"
        "                             i->stop_event = NULL;",
    )
    replace(
        "    endpipes(i->readypipes);\n    endpipes(i->ipipes);",
        "#ifdef __MINGW32__\n"
        "    if(i->stop_event){ CloseHandle(i->stop_event); }\n"
        "#endif\n"
        "    endpipes(i->readypipes);\n    endpipes(i->ipipes);",
    )
    replace(
        "mark_pipe_ready(ipipe pipes[static 2]){\n",
        "mark_pipe_ready(ipipe pipes[static 2]){\n"
        "#ifdef __MINGW32__\n"
        "  // Windows waits on icond, not this pipe. An undrained pipe fills up\n"
        "  // and blocks the reader while it holds ilock.\n"
        "  (void)pipes;\n  return;\n"
        "#endif\n",
    )
    replace(
        "  if(pthread_create(&ictx->tid, NULL, input_thread, ictx)){",
        "#ifdef __MINGW32__\n"
        "  ictx->stop_event = CreateEventW(NULL, TRUE, FALSE, NULL);\n"
        "  if(!ictx->stop_event){ free_inputctx(ictx); return -1; }\n"
        "#endif\n"
        "  if(pthread_create(&ictx->tid, NULL, input_thread, ictx)){",
    )
    replace(
        "  for(;;){\n    read_inputs_nblock(ictx);\n    // process anything we've read",
        "  for(;;){\n"
        "#ifdef __MINGW32__\n"
        "    if(WaitForSingleObject(ictx->stop_event, 0) == WAIT_OBJECT_0){ break; }\n"
        "#endif\n"
        "    read_inputs_nblock(ictx);\n"
        "#ifdef __MINGW32__\n"
        "    if(WaitForSingleObject(ictx->stop_event, 0) == WAIT_OBJECT_0){ break; }\n"
        "#endif\n"
        "    // process anything we've read",
    )
    replace(
        """  HANDLE handles[2];
  if(!ictx->stdineof){
    if(ictx->ibufvalid != sizeof(ictx->ibuf)){
      handles[ncount++] = ictx->stdinhandle;
    }
  }
  if(ncount == 0){
    handles[ncount++] = ictx->ipipes[0];
  }""",
        """  HANDLE handles[2];
  handles[ncount++] = ictx->stop_event;
  if(!ictx->stdineof && ictx->ibufvalid != sizeof(ictx->ibuf)){
    handles[ncount++] = ictx->stdinhandle;
  }""",
    )
    replace(
        "  }else if(d - WAIT_OBJECT_0 == 0){\n    *rifd = 1;",
        "  }else if(d == WAIT_OBJECT_0){\n"
        "    return 0; // shutdown event; input_thread checks it before processing\n"
        "  }else if(d == WAIT_OBJECT_0 + 1){\n    *rifd = 1;",
    )
    replace(
        """      free_inputctx(ti->ictx);
      ti->ictx = NULL;
    }
#endif
  }
  return ret;
}

int inputready_fd""",
        """      free_inputctx(ti->ictx);
      ti->ictx = NULL;
    }
#else
    if(ti->ictx){
      inputctx* ictx = ti->ictx;
      HANDLE reader = (HANDLE)pthread_gethandle(ictx->tid);
      SetEvent(ictx->stop_event);
      // The stop event wakes WaitForMultipleObjects. A pending CRT _read
      // must also be cancelled, otherwise CRT process teardown deadlocks
      // trying to close stdin. Retry to cover the race entering _read.
      while(WaitForSingleObject(reader, 0) == WAIT_TIMEOUT){
        CancelSynchronousIo(reader);
        WaitForSingleObject(reader, 10);
      }
      ret |= pthread_join(ictx->tid, NULL);
      free_inputctx(ictx);
      ti->ictx = NULL;
    }
#endif
  }
  return ret;
}

int inputready_fd""",
    )
    path.write_text(text)


if __name__ == "__main__":
    patch_input(pathlib.Path(sys.argv[1]))
