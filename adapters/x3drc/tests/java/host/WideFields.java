import org.web3d.x3d.sai.SFVec3f;

/** Exercise the last declaration of all four Script field access types. */
public class WideFields extends Base {
  @Override
  public void initialize() {
    float[] initial = new float[3];
    this.<SFVec3f>field("boundaryInitial").getValue(initial);
    on("boundaryInput", event -> {
      float[] input = new float[3];
      float[] state = new float[3];
      ((SFVec3f) event.getSource()).getValue(input);
      this.<SFVec3f>field("boundaryState").getValue(state);
      for (int dimension = 0; dimension < input.length; ++dimension)
        input[dimension] += initial[dimension] + state[dimension];
      this.<SFVec3f>field("boundaryOutput").setValue(input);
    });
  }
}
