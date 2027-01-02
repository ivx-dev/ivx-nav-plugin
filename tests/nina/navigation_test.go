// The navigation's tools and rules as Nina's port takes them: laid into nina-car's package by tests/nina/run.
package port

import (
	"context"
	"os"
	"strings"
	"sync"
	"testing"
	"time"

	"google.golang.org/protobuf/proto"
	"google.golang.org/protobuf/reflect/protoreflect"
	"google.golang.org/protobuf/types/dynamicpb"

	"github.com/nina-ai-dev/nina-core/dialoguegate"
)

// navNode answers in the plugin's place.
type navNode struct {
	mu    sync.Mutex
	able  string
	went  string // what `go` says after a NavGoTo
	say   string
	no    bool // it answers a deed with PLUGIN_REFUSED
	calls []string
	last  protoreflect.Message
}

func (n *navNode) ask(_ context.Context, req, rep proto.Message) error {
	n.mu.Lock()
	defer n.mu.Unlock()
	name, m := string(req.ProtoReflect().Descriptor().Name()), rep.(*dynamicpb.Message)
	n.calls, n.last = append(n.calls, name), req.ProtoReflect()
	put := func(m protoreflect.Message, f, v string) {
		d := m.Descriptor().Fields().ByName(protoName(f))
		if d.Enum() != nil {
			m.Set(d, valueOf(enumValue(d.Enum(), v)))
		} else {
			m.Set(d, protoreflect.ValueOfString(v))
		}
	}
	state := protoreflect.Message(m)
	if name != "NavTripNow" {
		reason := "PLUGIN_OK"
		if n.no {
			reason = "PLUGIN_REFUSED"
		}
		put(m, "reason", reason)
		state = m.Mutable(m.Descriptor().Fields().ByName("state")).Message()
	}
	put(state, "able", n.able)
	if n.went != "" {
		put(state, "go", n.went)
	}
	if n.say != "" {
		put(state, "say", n.say)
	}
	return nil
}

func (n *navNode) set(able, went, say string, no bool) {
	n.mu.Lock()
	defer n.mu.Unlock()
	n.able, n.went, n.say, n.no, n.calls = able, went, say, no, nil
}

func (n *navNode) made(what string) (c int) {
	n.mu.Lock()
	defer n.mu.Unlock()
	for _, x := range n.calls {
		if x == what {
			c++
		}
	}
	return c
}

func navigation(t *testing.T, n *navNode) (*life, *herSide) {
	t.Helper()
	l, h, why := lifeWith(t, n.ask, nil, os.Getenv("NAVIGATION_ROOT"))
	if l == nil {
		t.Fatal("not taken: ", why)
	}
	go l.follow()
	return l, h
}

const started = "To Turda: 45 kilometres, about 40 minutes, there at 19:40."

// What stands in the way is said before the plugin is asked; with a map and a position it is asked once.
func TestNavigationGoNeedsAMapAndAPosition(t *testing.T) {
	n := &navNode{able: "NAV_READY"}
	l, _ := navigation(t, n)
	for _, c := range []struct{ able, says string }{
		{"NAV_NO_MAP", "There is no map on this car yet. One can be loaded in Settings, under Plugins, Navigation, Maps."},
		{"NAV_NO_POSITION", "It isn't known where the car is right now, so no way can be worked out. It can as soon as the car has its position again."},
		{"NAV_ABLE_UNKNOWN", "The navigation doesn't say whether it is ready, so nothing was started."},
	} {
		n.set(c.able, "", "", false)
		st, text := l.a.Call(context.Background(), "navigation_go", map[string]any{"place": "Turda"})
		if st != "refused" || n.made("NavGoTo") != 0 || !strings.Contains(text, c.says) {
			t.Errorf("%s: %s %q, %d calls", c.able, st, text, n.made("NavGoTo"))
		}
	}
	n.set("NAV_READY", "NAV_GO_STARTED", started, false) // CONTROL
	st, text := l.a.Call(context.Background(), "navigation_go", map[string]any{"street": "Strada Victoriei", "number": "14", "town": "Turda"})
	if (st != "done" && st != "sent") || n.made("NavGoTo") != 1 || !strings.Contains(text, started) {
		t.Fatalf("%s %q, %d calls", st, text, n.made("NavGoTo"))
	}
}

// A question is what she is answered with, and it is no deed that came about; the answer to it goes as a choice.
func TestNavigationAQuestionComesBack(t *testing.T) {
	n := &navNode{able: "NAV_READY"}
	l, h := navigation(t, n)
	n.set("NAV_READY", "NAV_GO_WHICH", "Strada Horea or Aleea Horea?", true) // it was found at once
	if st, text := l.a.Call(context.Background(), "navigation_go", map[string]any{"street": "Horea", "town": "Cluj"}); st != "failed" || !strings.Contains(text, "Strada Horea or Aleea Horea?") {
		t.Fatalf("%s %q", st, text)
	}
	n.set("NAV_READY", "NAV_GO_WHICH", "Strada Horea or Aleea Horea?", false) // only after her call was answered
	st, text := l.a.Call(context.Background(), "navigation_go", map[string]any{"street": "Horea", "town": "Cluj"})
	if st == "done" || !strings.Contains(text, "Strada Horea or Aleea Horea?") {
		t.Fatalf("%s %q", st, text)
	}
	if end := h.settled(t, 2*time.Second); strings.Contains(end, "confirmed") {
		t.Fatalf("a question is taken for a start: %s", end)
	}
	n.set("NAV_READY", "NAV_GO_STARTED", started, false)
	l.a.Call(context.Background(), "navigation_go", map[string]any{"choice": 2})
	n.mu.Lock()
	defer n.mu.Unlock()
	for _, x := range n.calls {
		if x == "NavGoTo" {
			return
		}
	}
	t.Fatal("the choice was not carried")
}

// Stopping, saving and forgetting need neither a map nor a position; a read needs no rule; what the plugin refuses comes back in its words.
func TestNavigationTheOtherDeeds(t *testing.T) {
	n := &navNode{able: "NAV_NO_POSITION"}
	l, _ := navigation(t, n)
	for _, c := range []struct {
		tool, message string
		args          map[string]any
	}{
		{"navigation_stop", "NavEnd", nil},
		{"navigation_save", "NavSave", map[string]any{"name": "home", "here": true}},
		{"navigation_forget", "NavUnsave", map[string]any{"name": "home"}},
	} {
		n.set("NAV_NO_POSITION", "", "It is so.", false)
		if st, text := l.a.Call(context.Background(), c.tool, c.args); st != "done" || n.made(c.message) != 1 || !strings.Contains(text, "It is so.") {
			t.Errorf("%s: %s %q, %d calls", c.tool, st, text, n.made(c.message))
		}
		n.set("NAV_NO_POSITION", "", "It cannot be.", true)
		if st, text := l.a.Call(context.Background(), c.tool, c.args); st != "failed" || !strings.Contains(text, "It cannot be.") {
			t.Errorf("%s refused: %s %q", c.tool, st, text)
		}
	}
	if st, text := l.a.Call(context.Background(), "navigation_now", nil); st != "ok" || !strings.Contains(text, "NAV_NO_POSITION") {
		t.Errorf("navigation_now: %s %q", st, text)
	}
}

// Only a person's own request drives, stops, saves or forgets; to read, a question is enough.
func TestNavigationOnlyAtAPersonsRequest(t *testing.T) {
	n := &navNode{able: "NAV_READY"}
	l, _ := navigation(t, n)
	g := NewGate(func(string, string, any) {}, l.a.cfg.Core.NoDeed)
	funcs := map[string]dialoguegate.ToolFunc{}
	for _, p := range l.a.plugins {
		for _, vt := range l.a.toolsOf(p) {
			_, funcs[vt.Name] = g.Tool(vt)
		}
	}
	for i, c := range []struct {
		words, act, tool, message string
		args                      map[string]any
		done                      bool
	}{
		{"We were in Turda last summer.", "statement", "navigation_go", "NavGoTo", map[string]any{"place": "Turda"}, false},
		{"How far is Turda?", "question", "navigation_go", "NavGoTo", map[string]any{"place": "Turda"}, false},
		{"My home is nice.", "statement", "navigation_do", "NavUnsave", map[string]any{"what": "forget", "name": "home"}, false},
		{"Is it still guiding?", "question", "navigation_do", "NavEnd", map[string]any{"what": "stop"}, false},
		{"Take me to Turda.", "request", "navigation_go", "NavGoTo", map[string]any{"place": "Turda"}, true}, // CONTROL, each
		{"Save this place as home.", "request", "navigation_do", "NavSave", map[string]any{"what": "save", "name": "home", "here": true}, true},
		{"Stop the navigation.", "request", "navigation_do", "NavEnd", map[string]any{"what": "stop"}, true},
		{"Forget my home address.", "request", "navigation_do", "NavUnsave", map[string]any{"what": "forget", "name": "home"}, true},
	} {
		n.set("NAV_READY", "NAV_GO_STARTED", started, false)
		g.G.Observe(map[string]any{"ev": "turn", "turn": string(rune('1' + i)), "text": c.words})
		args := map[string]any{"act": c.act, "evidence": strings.TrimRight(c.words, ".?"), dialoguegate.SaidTo: dialoguegate.AddressedHer}
		for k, v := range c.args {
			args[k] = v
		}
		if r := funcs[c.tool](context.Background(), args); (n.made(c.message) == 1) != c.done {
			t.Errorf("%q: %s called %d times: %v", c.words, c.message, n.made(c.message), r)
		}
	}
}
