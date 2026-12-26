"""Generate the CI workflow from the stage plan and the checked-in template."""

from pathlib import Path

from .config import REPOSITORY_ROOT

TEMPLATE_PATH = REPOSITORY_ROOT / ".github" / "ci" / "ci-validation.yml.in"

BUILD_JOB_TEMPLATE = """  build-stage-@@STAGE@@:
    name: ${{ matrix.display_name }}
    needs: @@NEEDS@@
    if: @@CONDITION@@
    runs-on: ${{ matrix.os }}
    strategy:
      fail-fast: false
      matrix: ${{ fromJSON(needs.plan.outputs.build_@@STAGE@@) }}
    steps:
      - uses: actions/checkout@v4
      - uses: ./.github/actions/build-module
        with:
          stage: "@@STAGE@@"
          preset: ${{ matrix.preset }}
          platform: ${{ matrix.platform }}
          graphics: ${{ matrix.graphics }}
          module: ${{ matrix.module }}
"""

TEST_JOB_TEMPLATE = """  test-stage-@@STAGE@@:
    name: ${{ matrix.display_name }}
    needs: [plan, validate-plan, build-stage-@@STAGE@@]
    if: @@CONDITION@@
    runs-on: ${{ matrix.os }}
    strategy:
      fail-fast: false
      matrix: ${{ fromJSON(needs.plan.outputs.test_@@STAGE@@) }}
    steps:
      - uses: actions/checkout@v4
      - uses: ./.github/actions/test-module
        with:
          stage: "@@STAGE@@"
          preset: ${{ matrix.preset }}
          platform: ${{ matrix.platform }}
          graphics: ${{ matrix.graphics }}
          test_targets: ${{ matrix.test_targets }}
          test_labels: ${{ matrix.test_labels }}
          extra_targets: ${{ matrix.extra_targets }}
"""


def _render_plan_outputs(stage_count: int) -> str:
    lines = []
    for stage in range(stage_count):
        for key in ("build", "test", "build_needed", "test_needed"):
            lines.append(
                f"      {key}_{stage}: ${{{{ steps.plan.outputs.{key}_{stage} }}}}"
            )
    lines.append("      package_needed: ${{ steps.plan.outputs.package_needed }}")
    lines.append(
        "      plan_validation_needed: ${{ steps.plan.outputs.plan_validation_needed }}"
    )
    return "\n".join(lines)


def _render_build_job(stage: int) -> str:
    if stage == 0:
        needs = "[plan, validate-plan]"
        condition = (
            "${{ !cancelled() && needs.plan.outputs.build_needed_0 == 'true'"
            " && needs.validate-plan.result == 'success' }}"
        )
    else:
        previous = stage - 1
        needs = f"[plan, validate-plan, build-stage-{previous}]"
        condition = (
            f"${{{{ !cancelled() && needs.plan.outputs.build_needed_{stage} == 'true'"
            " && needs.validate-plan.result == 'success'"
            f" && ((needs.plan.outputs.build_needed_{previous} == 'true'"
            f" && needs['build-stage-{previous}'].result == 'success')"
            f" || (needs.plan.outputs.build_needed_{previous} == 'false'"
            f" && needs['build-stage-{previous}'].result == 'skipped')) }}}}"
        )
    return (
        BUILD_JOB_TEMPLATE
        .replace("@@STAGE@@", str(stage))
        .replace("@@NEEDS@@", needs)
        .replace("@@CONDITION@@", condition)
    )


def _render_test_job(stage: int) -> str:
    condition = (
        f"${{{{ !cancelled() && needs.plan.outputs.test_needed_{stage} == 'true'"
        " && needs.validate-plan.result == 'success'"
        f" && ((needs.plan.outputs.build_needed_{stage} == 'true'"
        f" && needs['build-stage-{stage}'].result == 'success')"
        f" || (needs.plan.outputs.build_needed_{stage} == 'false'"
        f" && needs['build-stage-{stage}'].result == 'skipped')) }}}}"
    )
    return (
        TEST_JOB_TEMPLATE
        .replace("@@STAGE@@", str(stage))
        .replace("@@CONDITION@@", condition)
    )


def render_workflow(plan: dict) -> str:
    stage_count = max(
        len(variant["stages"])
        for variant in plan["variants"].values()
    )
    stage_jobs = []
    for stage in range(stage_count):
        stage_jobs.append(_render_build_job(stage))
        stage_jobs.append(_render_test_job(stage))
    template = TEMPLATE_PATH.read_text(encoding="utf-8")
    return (
        template
        .replace("@@PLAN_OUTPUTS@@", _render_plan_outputs(stage_count))
        .replace("@@STAGE_JOBS@@", "\n".join(stage_jobs))
    )
