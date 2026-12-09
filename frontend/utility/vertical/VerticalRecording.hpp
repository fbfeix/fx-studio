#pragma once

#include <obs.hpp>

#include <functional>
#include <string>
#include <vector>

namespace OBS::Vertical {

/* Records the vertical canvas into its own file. It copies the main recording's
 * output type, container, encoders and audio tracks (with its own encoder
 * instances) and writes "<name>-vertical.<ext>" next to that file. It starts
 * and stops on its own, not together with the main recording. */
class VerticalRecording {
public:
	bool Start(obs_output_t *mainOutput, obs_canvas_t *canvas);
	void Stop(bool force);
	void SetPaused(bool paused);
	/* Release the output and encoders; required before libobs shuts down. */
	void Reset();
	[[nodiscard]] bool Active() const;
	[[nodiscard]] const char *LastError() const;
	[[nodiscard]] const std::string &LastPath() const noexcept { return lastPath; }
	/* Called on the output thread when a vertical file finishes. */
	void SetStoppedCallback(std::function<void(int code)> callback) { onStopped = std::move(callback); }

private:
	struct Session {
		OBSOutputAutoRelease output;
		OBSEncoderAutoRelease videoEncoder;
		std::vector<OBSEncoderAutoRelease> audioEncoders;
		OBSSignal stopSignal;
	};

	static void OnOutputStop(void *data, calldata_t *params);

	/* Drop finished sessions; keep those still writing their encoder backlog. */
	void PruneFinishing();

	Session current;
	/* Stopped gracefully but still draining, so a new recording can start
	 * right away without cutting off the previous file. */
	std::vector<Session> finishing;
	std::string lastPath;
	std::function<void(int code)> onStopped;
};

} // namespace OBS::Vertical
