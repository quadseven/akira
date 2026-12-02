package server

import (
	"net/http"
	"net/http/httptest"
	"testing"

	"akira-companion/internal/state"
)

func newTestServer(t *testing.T) (*Server, string) {
	t.Helper()
	t.Setenv("XDG_CONFIG_HOME", t.TempDir())
	t.Setenv("HOME", t.TempDir())
	st := state.NewAppState()
	st.SetTokens(&state.Tokens{AccessToken: "a", RefreshToken: "r", ExpiresIn: 3600, ObtainedAt: 4102444800})
	key, err := st.EnsurePairingKey()
	if err != nil {
		t.Fatal(err)
	}
	return New(st), key
}

func TestTokenRequiresPairingKey(t *testing.T) {
	s, key := newTestServer(t)

	cases := []struct {
		name   string
		header string
		want   int
	}{
		{"missing", "", http.StatusUnauthorized},
		{"wrong", "Bearer nope", http.StatusUnauthorized},
		{"no scheme", key, http.StatusUnauthorized},
		{"valid", "Bearer " + key, http.StatusOK},
	}
	for _, c := range cases {
		t.Run(c.name, func(t *testing.T) {
			req := httptest.NewRequest(http.MethodGet, "/token", nil)
			if c.header != "" {
				req.Header.Set("Authorization", c.header)
			}
			rec := httptest.NewRecorder()
			s.handleToken(rec, req)
			if rec.Code != c.want {
				t.Fatalf("got %d, want %d", rec.Code, c.want)
			}
		})
	}
}

func TestPairingKeyStable(t *testing.T) {
	s, key := newTestServer(t)
	again, err := s.state.EnsurePairingKey()
	if err != nil || again != key || len(key) != 32 {
		t.Fatalf("key not stable or wrong length: %q %q %v", key, again, err)
	}
}
