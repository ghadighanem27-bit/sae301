package reseau;

/**
 * Transfer object for OK_VOTE: the battle and its votes after the vote.
 */
public class ResultatVote {

    /** Identifier of the battle. */
    private final int battleId;

    /** Votes of card A. */
    private final int votesA;

    /** Votes of card B. */
    private final int votesB;

    /**
     * Creates a vote result.
     *
     * @param battleId identifier of the battle
     * @param votesA   votes of card A
     * @param votesB   votes of card B
     */
    public ResultatVote(int battleId, int votesA, int votesB) {
        this.battleId = battleId;
        this.votesA = votesA;
        this.votesB = votesB;
    }

    /**
     * Returns the identifier of the battle.
     *
     * @return the battle identifier
     */
    public int getBattleId() {
        return battleId;
    }

    /**
     * Returns the votes of card A.
     *
     * @return the votes of card A
     */
    public int getVotesA() {
        return votesA;
    }

    /**
     * Returns the votes of card B.
     *
     * @return the votes of card B
     */
    public int getVotesB() {
        return votesB;
    }
}
